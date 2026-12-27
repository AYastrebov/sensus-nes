/* SPDX-License-Identifier: GPL-2.0-only
 * The second thread: finds the games on the USB sticks and on the unit, copies them there, reads one, and plays it with QuickNES. The first thread leaves its wishes in a few numbers and
 * looks at a few others; the pictures change hands without a lock: one is being drawn into, one is on the screen, and the number of the newest is in
 * `newest`. */
#include "app.h"
#include <stdlib.h>
#include <string.h>
#include "Nes_Emu.h"

/* ---- between the threads ---- */
enum { WISH_NONE, WISH_LEAVE, WISH_RESET, WISH_END, WISH_COPY_ALL, WISH_GAME = 16, PLAY = 0, COPY, REMOVE, KINDS };         /* and from WISH_GAME on: (list * GAMES + number) * KINDS + what */
#define SET(x, v) __atomic_store_n(&x, v, __ATOMIC_SEQ_CST)
#define GET(x) __atomic_load_n(&x, __ATOMIC_SEQ_CST)
#define SWAP(x, v) __atomic_exchange_n(&x, v, __ATOMIC_SEQ_CST)
static volatile int phase = LIST, trouble, running, pad, fingers, sounding, ended, told, copied;
static volatile unsigned wish;

int game_phase(void) { return GET(phase); }
int game_trouble(void) { return GET(trouble); }
int game_copied(void) { return GET(copied); }
int game_has_sound(void) { return GET(sounding); }
void game_leave(void) { SET(wish, WISH_LEAVE); }
void game_reset(void) { SET(wish, WISH_RESET); }
void game_run(int on) { SET(running, on); }
void game_pad(int bits, int n) { SET(pad, bits & 0xFF); if (n > GET(fingers)) SET(fingers, n); }

/* ---- the games on the sticks, and those that were copied to the unit: data\games\. Names are never logged: other apps can read the log. ---- */
enum { GAMES = 2000, FOLDERS = 500, DEEP = 6 };
typedef struct { wchar_t path[260]; unsigned short name, stick; DWORD size; int here; } Found;                            /* where the name and the part after \UH1\ begin; here: on the unit */
static Found games[GAMES];
static unsigned short order[GAMES];
static wchar_t library[260];                             /* data\games\ */
static int count, more;                                  /* more: not all have room */
static unsigned list_number;
static wchar_t text[1 << 18];

const wchar_t *game_list(void) { return GET(told) ? text : 0; }
void game_list_taken(void) { SET(told, 0); }

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
/* Is `kept` the name that copy() gives to `name`? 1: the same; 2: with a number before .nes, which another game may have by itself ("Ninja 2") */
static int copy_of(const wchar_t *kept, const wchar_t *name)
{
  size_t stem = ihu_wcslen(name) - 4;
  int numbered = 0;
  for (size_t i = 0; i < stem; i++) if (low(kept[i]) != low(name[i])) return 0;           /* ends at a shorter one's 0 too */
  kept += stem;
  if (*kept == ' ' && kept[1] >= '1' && kept[1] <= '9') for (kept++, numbered = 1; *kept >= '0' && *kept <= '9'; kept++) {}
  return *kept == '.' && ihu_wcslen(kept) == 4 ? 1 + numbered : 0;
}
/* byte for byte. One that cannot be read is another one: then a game is in the list twice, never missing */
static int same_bytes(const wchar_t *a, const wchar_t *b)
{
  static BYTE one[2][16384];                             /* the second thread only */
  DWORD n = 0, m = 0;
  int same = 0;
  HANDLE f = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  HANDLE g = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE && g != INVALID_HANDLE_VALUE)
    for (;;) {
      if (!ReadFile(f, one[0], sizeof one[0], &n, 0) || !ReadFile(g, one[1], sizeof one[1], &m, 0) || n != m || memcmp(one[0], one[1], n)) break;
      if (n < sizeof one[0]) { same = 1; break; }        /* the sizes are the same: both end here */
    }
  if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
  if (g != INVALID_HANDLE_VALUE) CloseHandle(g);
  return same;
}
static int less(const Found *a, const Found *b)          /* the unit's own come first */
{
  if (a->here != b->here) return a->here;
  const wchar_t *p = a->path + a->name, *q = b->path + b->name;
  while (*p && low(*p) == low(*q)) { p++; q++; }
  return low(*p) < low(*q);
}
static int is_game(const WIN32_FIND_DATAW *f)
{
  size_t n = ihu_wcslen(f->cFileName);
  const wchar_t *e = f->cFileName + n - 4;
  return !(f->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n > 4 && f->cFileName[0] != '.' /* a Mac's shadow of a file */ &&
         e[0] == '.' && low(e[1]) == 'n' && low(e[2]) == 'e' && low(e[3]) == 's';
}

/* The same game is not listed twice: the unit's copy is there without the stick. A name and a size say so; where the unit's name has a number more,
 * only the bytes do, since the games of one kind of cartridge are of one size and "Ninja 2" is no copy of "Ninja". dir: with \ at the end */
static int is_here(const wchar_t *dir, const WIN32_FIND_DATAW *f)
{
  for (int i = 0; i < count && games[i].here; i++) {
    int how = games[i].size == f->nFileSizeLow ? copy_of(games[i].path + games[i].name, f->cFileName) : 0;
    if (how == 2) {
      wchar_t path[300];
      wsprintfW(path, L"%s%s", dir, f->cFileName);
      how = same_bytes(games[i].path, path);
    }
    if (how) return 1;
  }
  return 0;
}

static struct { wchar_t path[260]; int deep; } folders[FOLDERS];
static int folder_count;
/* dir: with \ at the end. Its games; deep: how many folders it lies in, or -1 for the unit's own, of which no folders are wanted */
static void look_into(const wchar_t *dir, unsigned stick, int deep)
{
  WIN32_FIND_DATAW f;
  wchar_t pattern[300];
  size_t n = ihu_wcslen(dir);
  wsprintfW(pattern, L"%s*", dir);
  HANDLE h = FindFirstFileW(pattern, &f);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    size_t m = ihu_wcslen(f.cFileName);
    if (n + m > 256 || GET(wish) == WISH_END) continue;
    if (is_game(&f)) {
      if (deep >= 0 && is_here(dir, &f)) continue;
      if (count == GAMES) { more = 1; break; }
      Found *g = &games[count++];
      wsprintfW(g->path, L"%s%s", dir, f.cFileName);
      g->name = (unsigned short)n;
      g->stick = (unsigned short)stick;
      g->size = f.nFileSizeLow;
      g->here = deep < 0;
    } else if (deep >= 0 && deep < DEEP && f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && f.cFileName[0] != '.') {
      if (folder_count == FOLDERS) { more = 1; continue; }
      folders[folder_count].deep = deep + 1;
      wsprintfW(folders[folder_count++].path, L"%s%s\\", dir, f.cFileName);
    }
  } while (FindNextFileW(h, &f));
  FindClose(h);
}

/* a number that changes when a stick comes or goes; with look, their games too */
static unsigned sticks(int look)
{
  WIN32_FIND_DATAW f;
  unsigned sum = 1;
  HANDLE h = FindFirstFileW(L"\\UH*", &f);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    wchar_t dir[270];
    if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
    for (const wchar_t *c = f.cFileName; *c; c++) sum = sum * 31 + *c;
    sum = sum * 31 + '\\';
    if (!look) continue;
    wsprintfW(dir, L"\\%s\\", f.cFileName);
    unsigned stick = (unsigned)ihu_wcslen(dir);
    folder_count = 0;
    look_into(dir, stick, 0);
    for (int i = 0; i < folder_count && GET(wish) != WISH_END; i++) look_into(folders[i].path, stick, folders[i].deep);   /* it grows meanwhile: the upper ones come first */
  } while (FindNextFileW(h, &f));
  FindClose(h);
  return sum;
}

static unsigned seen;                                    /* sticks() at the last list */
static void list(void)
{
  count = more = 0;
  look_into(library, (unsigned)ihu_wcslen(library), -1);
  int own = count;
  unsigned s = seen = sticks(1);
  for (int i = 0; i < count; i++) {
    int k = i;
    for (; k > 0 && less(&games[i], &games[order[k - 1]]); k--) order[k] = order[k - 1];
    order[k] = (unsigned short)i;
  }
  while (GET(told) && GET(wish) != WISH_END) Sleep(5);   /* the first thread still has the one before */
  list_number++;
  size_t o = 24;                                         /* the first line is written last */
  int shown = 0;
  for (; shown < count && o < sizeof text / 2 - 620; shown++) {
    const Found *g = &games[order[shown]];
    text[o++] = '\n';
    for (const wchar_t *c = g->path + g->name; c[4]; c++) text[o++] = *c;
    text[o++] = '\t';
    for (int i = g->stick; i < g->name - 1; i++) text[o++] = g->path[i];
    text[o++] = '\t';
    text[o++] = g->here ? '1' : '0';
  }
  text[o] = 0;
  if (shown < count) more = 1;
  count = shown;
  wsprintfW(text, L"%u\t%d", list_number, more);
  o = ihu_wcslen(text);
  while (o < 24) text[o++] = ' ';
  ihu_log(L"[game] sticks: %s, games: %d, on the unit: %d%s", s > 1 ? L"yes" : L"none", count, own, more ? L", and more that have no room" : L"");
  SET(told, 1);
}

static void wish_for(int what, int number, int list_of, int now)
{
  if (number < 0 || number >= GAMES) return;
  SET(trouble, NOTHING);
  SET(phase, now);
  SET(wish, WISH_GAME + ((unsigned)list_of * GAMES + (unsigned)number) * KINDS + (unsigned)what);
}
void game_play(int number, int list_of) { wish_for(PLAY, number, list_of, LOADING); }
void game_copy(int number, int list_of)
{
  if (GET(phase) != LIST || GET(ended)) return;
  SET(copied, 0);
  if (number >= 0) { wish_for(COPY, number, list_of, COPYING); return; }
  SET(trouble, NOTHING);
  SET(phase, COPYING);
  SET(wish, WISH_COPY_ALL);
}
void game_remove(int number, int list_of) { if (GET(phase) == LIST && !GET(ended)) wish_for(REMOVE, number, list_of, COPYING); }

/* ---- the picture ---- */
#define FRESH 4u
static unsigned short pictures[3][PICTURE_W * PICTURE_H], colours[nes_emu_color_table_size];
static unsigned newest = 1, drawing = 0, showing = 2;
static volatile int pictured;

int game_fresh(void) { return (GET(newest) & FRESH) != 0; }
const unsigned short *game_picture(int *fresh)
{
  *fresh = game_fresh();
  if (*fresh) showing = SWAP(newest, showing) & 3;
  return GET(pictured) ? pictures[showing] : 0;
}

/* ---- the console ---- */
enum { LARGEST = 8 << 20, KEPT_LARGEST = 1 << 20, EVERY = 600 };
static nes_emu_t nes;
static unsigned char pixels[nes_emu_buffer_width * (nes_emu_image_height + 8)];
static short sound[2048 * 2];
static BYTE *cartridge;
static int plays, rate;

static void show(void)
{
  const nes_emu_frame_t *f = &nes.frame;
  unsigned short now[nes_emu_max_palette_size], *to = pictures[drawing];
  for (int i = 0; i < nes_emu_max_palette_size; i++) now[i] = colours[f->palette[i] & (nes_emu_color_table_size - 1)];
  for (int y = 0; y < PICTURE_H; y++) {
    const unsigned char *from = f->pixels + (y + (nes_emu_image_height - PICTURE_H) / 2) * f->pitch;
    for (int x = 0; x < PICTURE_W; x++) *to++ = now[*from++];
  }
  drawing = SWAP(newest, drawing | FRESH) & 3;
  SET(pictured, 1);
}

static int refuse(int why, const wchar_t *what, unsigned n)
{
  ihu_log(L"[game] not played: %s %u", what, n);
  nes_emu_close(&nes);                                   /* it reads the file in place */
  if (cartridge) { ihu_free(cartridge); cartridge = 0; }
  SET(trouble, why);
  SET(phase, LIST);
  return 0;
}

/* the whole file into `cartridge`; what is wrong, or NOTHING. n: its bytes, or the error's number */
static int read_file(const wchar_t *path, DWORD *n)
{
  DWORD size, got = 0, all = 0;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) { *n = GetLastError(); return UNREADABLE; }
  size = *n = GetFileSize(f, 0);
  if (size > LARGEST) { CloseHandle(f); return TOO_LARGE; }
  if (!(cartridge = ihu_alloc(size + 1))) { CloseHandle(f); return NO_MEMORY; }
  while (all < size && ReadFile(f, cartridge + all, size - all < 65536 ? size - all : 65536, &got, 0) && got) all += got;
  if (all < size) { *n = GetLastError(); ihu_free(cartridge); cartridge = 0; }
  CloseHandle(f);
  return all < size ? UNREADABLE : NOTHING;
}

/* ---- a whole file or none: it has its name only once it is on the disk. Only data\games\ and data\saves\ are ever written to ---- */
enum { SPARE_MB = 500 };                                 /* stays free on the disk: the unit's own programs need it too */
static int put_file(const wchar_t *who, const wchar_t *part, const wchar_t *path, const BYTE *bytes, DWORD n, int anew)
{
  HANDLE core = LoadLibraryW(L"coredll.dll");
  int (*move)(const wchar_t *, const wchar_t *) = core ? (int (*)(const wchar_t *, const wchar_t *))GetProcAddressW(core, L"MoveFileW") : 0;
  int (*room)(const wchar_t *, unsigned long long *, unsigned long long *, unsigned long long *) =
    core ? (int (*)(const wchar_t *, unsigned long long *, unsigned long long *, unsigned long long *))GetProcAddressW(core, L"GetDiskFreeSpaceExW") : 0;
  unsigned long long left, size, all;
  DWORD done = 0, put = 0, e = 0;
  if (room && room(library, &left, &size, &all) && left < ((unsigned long long)SPARE_MB << 20) + n) { ihu_log(L"[%s] no room: %u MB are free", who, (unsigned)(left >> 20)); return NO_ROOM; }
  HANDLE f = CreateFileW(part, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) { ihu_log(L"[%s] cannot be written: error %u", who, GetLastError()); return NOT_WRITTEN; }
  while (done < n && WriteFile(f, bytes + done, n - done < 65536 ? n - done : 65536, &put, 0) && put) done += put;
  if (done < n) e = GetLastError();
  FlushFileBuffers(f);
  CloseHandle(f);
  if (done == n && anew) DeleteFileW(path);              /* Windows CE moves nothing onto a file that is there. Between the two, `part` is the whole one: read_kept() */
  if (done == n && move && move(part, path)) return NOTHING;
  if (done == n) e = GetLastError();
  DeleteFileW(part);
  ihu_log(L"[%s] cannot be written: error %u", who, e);
  return e == 112 /* ERROR_DISK_FULL */ ? NO_ROOM : NOT_WRITTEN;
}

/* ---- what a game keeps: the memory that a battery kept in its cartridge, and the place it was left at. data\saves\ has both, under a number made of the
 * game's bytes: so the copy on the unit and the one on a stick share them, and no file there has the name of a game ---- */
static wchar_t saves[260];                               /* data\saves\ */
static unsigned game_sum, game_bytes;
static BYTE battery[sizeof nes.emu.extra_ram];           /* as it was written last */
static int battery_size;                                 /* 0: this cartridge has none */

static void kept_name(wchar_t *path, const wchar_t *kind, int unfinished)
{
  wsprintfW(path, L"%s%08x-%x.%s%s", saves, game_sum, game_bytes, kind, unfinished ? L".new" : L"");
}
/* a kept file, whole, or 0. The unfinished one counts where the other is missing: it was whole before that one was deleted */
static BYTE *read_kept(const wchar_t *kind, DWORD *n)
{
  for (int i = 0; i < 2; i++) {
    wchar_t path[320];
    DWORD got = 0, all = 0;
    kept_name(path, kind, i);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) continue;
    DWORD size = GetFileSize(f, 0);
    BYTE *b = size && size <= KEPT_LARGEST ? ihu_alloc(size) : 0;
    while (b && all < size && ReadFile(f, b + all, size - all, &got, 0) && got) all += got;
    CloseHandle(f);
    if (b && all == size) { *n = size; return b; }
    if (b) ihu_free(b);
  }
  return 0;
}
static void keep(const wchar_t *kind, const BYTE *bytes, DWORD n)
{
  wchar_t part[320], path[320];
  kept_name(part, kind, 1);
  kept_name(path, kind, 0);
  int why = put_file(L"keep", part, path, bytes, n, 1);
  ihu_log(L"[keep] %s, %u bytes: %d (0 is good)", kind, n, why);
}

/* the battery's memory, if it is not what the file has */
static void keep_battery(void)
{
  if (!battery_size || !memcmp(battery, nes_emu_high_mem(&nes), (size_t)battery_size)) return;
  memcpy(battery, nes_emu_high_mem(&nes), (size_t)battery_size);
  keep(L"battery", battery, (DWORD)battery_size);
}
/* where the game is now: all of the console */
static void keep_place(void)
{
  size_t n = nes_emu_save_state(&nes, 0, 0);
  BYTE *b = n && n <= KEPT_LARGEST ? ihu_alloc(n) : 0;
  if (b && nes_emu_save_state(&nes, b, n) == n) keep(L"place", b, (DWORD)n);
  else ihu_log(L"[keep] the place cannot be kept: %u bytes", (unsigned)n);
  if (b) ihu_free(b);
}
/* a game has just been put in: it gets what was kept of it. A place that this emulator cannot read is left alone, and the game begins anew */
static void take_up(DWORD n)
{
  DWORD size = 0;
  BYTE *b;
  game_sum = 2166136261u; game_bytes = n;
  for (DWORD i = 0; i < n; i++) game_sum = (game_sum ^ cartridge[i]) * 16777619u;
  battery_size = nes_emu_has_battery_ram(&nes) ? (int)nes_emu_battery_ram_size(&nes) : 0;
  b = battery_size ? read_kept(L"battery", &size) : 0;
  if (b && size == (DWORD)battery_size) {
    if (nes_core_saves_extra_ram(&nes.emu)) memcpy(nes_emu_high_mem(&nes), b, size); else nes_emu_load_battery_ram(&nes, b, size);
  } else if (battery_size) nes_emu_reset(&nes, 1, 1);    /* else it would have what the game before left there */
  if (battery_size) ihu_log(L"[keep] the battery's memory is back: %d", b && size == (DWORD)battery_size);
  if (b) ihu_free(b);
  if (battery_size) memcpy(battery, nes_emu_high_mem(&nes), (size_t)battery_size);
  if ((b = read_kept(L"place", &size))) {
    nes_err_t err = nes_emu_load_state(&nes, b, size);
    ihu_log(L"[keep] the game goes on where it was left: %d", !err);
    ihu_free(b);
  }
}

static int insert(const wchar_t *path)
{
  DWORD n;
  int why = read_file(path, &n);
  if (why) return refuse(why, why == UNREADABLE ? L"it cannot be read, error" : why == TOO_LARGE ? L"bytes:" : L"no memory for bytes:", n);
  unsigned kind = n > 7 ? cartridge[6] >> 4 | (cartridge[7] & 0xF0) : 0;
  if (n > 8 && (cartridge[7] & 0x0C) == 8) kind |= (cartridge[8] & 0x0Fu) << 8;
  nes_err_t err = nes_emu_load_ines(&nes, cartridge, n, 1);
  if (err) {
    if (!strcmp(err, "Truncated file")) return refuse(DAMAGED, L"it is cut short, bytes:", n);
    if (!strcmp(err, "Unsupported mapper")) return refuse(UNSUPPORTED, L"a cartridge of a kind that is not known:", kind);
    if (n < 4 || memcmp(cartridge, "NES\x1A", 4) || !cartridge[4]) return refuse(NOT_NES, L"not a game for the NES, bytes:", n);
    return refuse(NO_MEMORY, L"the emulator refuses it, bytes:", n);
  }
  ihu_log(L"[game] a cartridge of kind %u, %u bytes, battery: %d", kind, n, nes_emu_has_battery_ram(&nes) != 0);
  take_up(n);
  SET(pictured, 0);
  __atomic_and_fetch(&newest, 3, __ATOMIC_SEQ_CST);
  SET(trouble, NOTHING);
  SET(phase, GAME);
  return 1;
}

/* ---- copies on the unit's hard disk, so that the stick can stay at home ---- */
static int write_file(const wchar_t *path, DWORD n)
{
  wchar_t part[300];
  wsprintfW(part, L"%sunfinished", library);
  return put_file(L"copy", part, path, cartridge, n, 0);
}

static int copy(const Found *g)
{
  wchar_t to[300];
  WIN32_FIND_DATAW f;
  DWORD n;
  const wchar_t *name = g->path + g->name;
  size_t stem = ihu_wcslen(name) - 4;
  int why = read_file(g->path, &n);
  if (why) { ihu_log(L"[copy] not read: %d, %u", why, n); return why; }
  if (n < 16 || memcmp(cartridge, "NES\x1A", 4)) why = NOT_NES;
  /* another game may have the name already: then this one gets a number */
  for (int i = 1; !why; i++) {
    size_t o = ihu_wcslen(library);
    memcpy(to, library, o * 2);
    if (o + stem > 245 || i == 100) { why = NOT_WRITTEN; break; }
    memcpy(to + o, name, stem * 2);
    if (i == 1) wsprintfW(to + o + stem, L".nes"); else wsprintfW(to + o + stem, L" %d.nes", i);
    HANDLE h = FindFirstFileW(to, &f);
    if (h == INVALID_HANDLE_VALUE) { why = write_file(to, n); break; }
    FindClose(h);
    if (f.nFileSizeLow == n && same_bytes(to, g->path)) break;   /* it is there. The size alone does not say so: the games of one kind of cartridge share it */
  }
  ihu_free(cartridge);
  cartridge = 0;
  return why;
}

static void copy_all(void)
{
  int of = 0, done = 0, left_out = 0, why = NOTHING;
  for (int i = 0; i < count; i++) of += !games[i].here;
  for (int i = 0; i < count; i++) {
    const Found *g = &games[order[i]];
    if (g->here) continue;
    SET(copied, done << 16 | of);
    if (GET(wish) != WISH_NONE) break;                   /* somebody has had enough */
    sound_idle();
    why = copy(g);
    if (why == NOT_NES || why == TOO_LARGE) { left_out++; why = NOTHING; }
    if (why) break;
    done++;
  }
  ihu_log(L"[copy] %d of %d, %d of them left out", done, of, left_out);
  SET(trouble, why ? why : left_out ? LEFT_OUT : NOTHING);
}

/* ---- what a run in a car is to tell ---- */
static unsigned frames, began, busy_ms, slowest, late;
static void count_anew(void) { unsigned a, b; frames = busy_ms = slowest = late = 0; began = GetTickCount(); SET(fingers, 0); screen_drawn(); sound_numbers(&a, &b); }
static void tell(void)
{
  unsigned dry, delay, ms = GetTickCount() - began;
  if (frames >= 60) {
    int with = GET(sounding);
    sound_numbers(&dry, &delay);
    ihu_log(L"[game] %u frames in %u ms, %u drawn; a frame takes %u us, the slowest %u ms; most fingers at once: %d", frames, ms, screen_drawn(), busy_ms * 1000 / frames, slowest, GET(fingers));
    if (with) ihu_log(L"[sound] ran out %u times, %u ms of it waiting", dry, delay);
    else ihu_log(L"[sound] none; %u frames came late", late);
  }
  count_anew();
}

/* 60.0988 frames a second, where no sound gives the speed */
static unsigned clock_start, clock_frames;
static void clock_wait(void)
{
  unsigned due = clock_start + (unsigned)((unsigned long long)++clock_frames * 16639267 / 1000000), now = GetTickCount();
  if ((int)(due - now) > 0) { Sleep(due - now); return; }
  if (now - due > 100) { late++; clock_start = now; clock_frames = 0; }
}

static void with_sound(void)
{
  int r = sound_open();
  if (r && r != rate) {
    if (nes_emu_set_sample_rate(&nes, r, 0)) { ihu_log(L"[sound] no memory for it"); sound_close(); r = 0; }
    else { rate = r; nes_emu_equalizer_t eq = nes.equalizer; nes_emu_set_equalizer(&nes, &eq); }
  }
  SET(sounding, r != 0);
  clock_start = GetTickCount(); clock_frames = 0;
}

static void frame(void)
{
  if (!plays) { plays = 1; ihu_log(L"[game] goes on"); with_sound(); count_anew(); }
  else if (!GET(sounding) && sound_back()) { tell(); with_sound(); }
  unsigned t = GetTickCount();
  nes_emu_emulate_frame(&nes, GET(pad), 0);
  int n = nes_emu_read_frames(&nes, sound, 2048);
  show();
  t = GetTickCount() - t;
  busy_ms += t;
  if (t > slowest) slowest = t;
  frames++;
  if (GET(sounding) && !sound_put(sound, n)) { SET(sounding, 0); clock_start = GetTickCount(); clock_frames = 0; }
  else if (!GET(sounding)) clock_wait();
  if (frames >= EVERY) { tell(); keep_battery(); }       /* every ten seconds, if the game has written to it: the unit may go out without a word */
}

static void rest(void)
{
  if (!plays) return;
  plays = 0;
  ihu_log(L"[game] waits");
  tell();
  sound_close();
  SET(sounding, 0);
  keep_battery();                                        /* the car may take the power away while the game waits */
  keep_place();
}

static DWORD work(void *unused)
{
  unsigned looked = 0;
  (void)unused;
  for (int i = 0; i < nes_emu_color_table_size; i++) {
    nes_emu_rgb_t c = nes_emu_colors[i];
    colours[i] = (unsigned short)((c.red & 0xF8) << 8 | (c.green & 0xFC) << 3 | c.blue >> 3);
  }
  nes_emu_init(&nes);
  rate = 44100;
  if (nes_emu_set_sample_rate(&nes, rate, 0)) { ihu_log(L"[game] no memory"); SET(trouble, NO_MEMORY); SET(ended, 1); return 0; }
  nes_emu_set_pixels(&nes, pixels, nes_emu_buffer_width);
  wsprintfW(library, L"%sdata\\games", app_folder());
  CreateDirectoryW(library, 0);
  wsprintfW(library, L"%sdata\\games\\", app_folder());
  wsprintfW(saves, L"%sdata\\saves", app_folder());
  CreateDirectoryW(saves, 0);
  wsprintfW(saves, L"%sdata\\saves\\", app_folder());
  list();
  for (;;) {
    unsigned w = SWAP(wish, WISH_NONE);
    if (w == WISH_END) break;
    if (w == WISH_RESET && GET(phase) == GAME) { ihu_log(L"[game] reset"); nes_emu_reset(&nes, 0, 0); }
    if (w == WISH_LEAVE && GET(phase) == GAME) {
      rest();
      nes_emu_close(&nes);
      ihu_free(cartridge); cartridge = 0;
      SET(phase, LIST);
      list();                                            /* another stick may be in the place of the one before */
    }
    if (w == WISH_COPY_ALL) { copy_all(); list(); SET(phase, LIST); }
    if (w >= WISH_GAME) {
      unsigned what = (w - WISH_GAME) % KINDS, number = (w - WISH_GAME) / KINDS % GAMES, of = (w - WISH_GAME) / KINDS / GAMES;
      const Found *g = of == list_number && number < (unsigned)count ? &games[order[number]] : 0;
      if (what == PLAY) {
        rest();
        nes_emu_close(&nes);
        if (cartridge) { ihu_free(cartridge); cartridge = 0; }
        if (!g) refuse(UNREADABLE, L"it is in an older list,", of);
        else if (!insert(g->path) && GET(trouble) == UNREADABLE) list();
      } else {
        int why = !g ? UNREADABLE : what == COPY ? copy(g) : g->here && !DeleteFileW(g->path) ? NOT_WRITTEN : NOTHING;
        ihu_log(what == COPY ? L"[copy] one: %d" : L"[copy] removed: %d", why);
        SET(trouble, why);
        list();
        SET(phase, LIST);
      }
    }
    if (GET(phase) == GAME && GET(running)) { frame(); continue; }
    rest();
    sound_idle();
    if (GET(phase) == LIST && GetTickCount() - looked > 1000) {
      looked = GetTickCount();
      unsigned s = sticks(0);
      if (s != seen) list();
    }
    Sleep(20);
  }
  rest();
  sound_idle();
  SET(ended, 1);
  return 0;
}

int game_start(void)
{
  HANDLE t = CreateThread(0, 0x40000, work, 0, 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */, 0);
  if (t) { CloseHandle(t); return 1; }
  ihu_log(L"[game] no thread: error %u", GetLastError());
  SET(trouble, NO_THREAD);
  SET(ended, 1);
  return 0;
}
void game_end(void)
{
  SET(running, 0);
  SET(wish, WISH_END);
  for (int i = 0; i < 100 && !GET(ended); i++) Sleep(20);
  if (!GET(ended)) ihu_log(L"[game] does not end");
}
