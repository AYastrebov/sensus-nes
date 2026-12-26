/* SPDX-License-Identifier: GPL-2.0-only
 * The second thread: finds the games on the USB sticks, reads one, and plays it with QuickNES. The first thread leaves its wishes in a few numbers and
 * looks at a few others; the pictures change hands without a lock: one is being drawn into, one is on the screen, and the number of the newest is in
 * `newest`. */
#include "app.h"
#include <stdlib.h>
#include <string.h>
#include "Nes_Emu.h"

/* ---- between the threads ---- */
enum { WISH_NONE, WISH_LEAVE, WISH_RESET, WISH_END, WISH_PLAY = 16 };                                                     /* and from there on: list * GAMES + number */
#define SET(x, v) __atomic_store_n(&x, v, __ATOMIC_SEQ_CST)
#define GET(x) __atomic_load_n(&x, __ATOMIC_SEQ_CST)
#define SWAP(x, v) __atomic_exchange_n(&x, v, __ATOMIC_SEQ_CST)
static volatile int phase = LIST, trouble, running, pad, fingers, sounding, ended, told;
static volatile unsigned wish;

int game_phase(void) { return GET(phase); }
int game_trouble(void) { return GET(trouble); }
int game_has_sound(void) { return GET(sounding); }
void game_leave(void) { SET(wish, WISH_LEAVE); }
void game_reset(void) { SET(wish, WISH_RESET); }
void game_run(int on) { SET(running, on); }
void game_pad(int bits, int n) { SET(pad, bits & 0xFF); if (n > GET(fingers)) SET(fingers, n); }

/* ---- the games on the sticks. Names are never logged: other apps can read the log. ---- */
enum { GAMES = 2000, FOLDERS = 500 };
typedef struct { wchar_t path[260]; unsigned short name, stick; } Found;                                                  /* where the name and the part after \UH1\ begin */
static Found games[GAMES];
static unsigned short order[GAMES];
static int count, more;                                  /* more: not all have room */
static unsigned list_number;
static wchar_t text[1 << 18];

const wchar_t *game_list(void) { return GET(told) ? text : 0; }
void game_list_taken(void) { SET(told, 0); }

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int less(const Found *a, const Found *b)
{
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

static wchar_t folders[FOLDERS][260];
static int folder_count;
/* dir: with \ at the end. Its games, and at the first level its folders too */
static void look_into(const wchar_t *dir, unsigned stick, int first)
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
      if (count == GAMES) { more = 1; break; }
      Found *g = &games[count++];
      wsprintfW(g->path, L"%s%s", dir, f.cFileName);
      g->name = (unsigned short)n;
      g->stick = (unsigned short)stick;
    } else if (first && f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && f.cFileName[0] != '.') {
      if (folder_count == FOLDERS) { more = 1; continue; }
      wsprintfW(folders[folder_count++], L"%s%s\\", dir, f.cFileName);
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
    look_into(dir, stick, 1);
    for (int i = 0; i < folder_count; i++) look_into(folders[i], stick, 0);
  } while (FindNextFileW(h, &f));
  FindClose(h);
  return sum;
}

static unsigned seen;                                    /* sticks() at the last list */
static void list(void)
{
  count = more = 0;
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
  for (; shown < count && o < sizeof text / 2 - 600; shown++) {
    const Found *g = &games[order[shown]];
    text[o++] = '\n';
    for (const wchar_t *c = g->path + g->name; c[4]; c++) text[o++] = *c;
    text[o++] = '\t';
    for (int i = g->stick; i < g->name - 1; i++) text[o++] = g->path[i];
  }
  text[o] = 0;
  if (shown < count) more = 1;
  count = shown;
  wsprintfW(text, L"%u\t%d", list_number, more);
  o = ihu_wcslen(text);
  while (o < 24) text[o++] = ' ';
  ihu_log(L"[game] sticks: %s, games: %d%s", s > 1 ? L"yes" : L"none", count, more ? L", and more that have no room" : L"");
  SET(told, 1);
}

void game_play(int number, int list_of) { if (number >= 0 && number < GAMES) { SET(trouble, NOTHING); SET(phase, LOADING); SET(wish, WISH_PLAY + (unsigned)list_of * GAMES + (unsigned)number); } }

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
enum { LARGEST = 8 << 20, EVERY = 600 };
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

static int insert(const wchar_t *path)
{
  DWORD n = 0, got = 0, all = 0;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) return refuse(UNREADABLE, L"it cannot be opened, error", GetLastError());
  n = GetFileSize(f, 0);
  if (n > LARGEST) { CloseHandle(f); return refuse(TOO_LARGE, L"bytes:", n); }
  if (!(cartridge = ihu_alloc(n + 1))) { CloseHandle(f); return refuse(NO_MEMORY, L"no memory for bytes:", n); }
  while (all < n && ReadFile(f, cartridge + all, n - all < 65536 ? n - all : 65536, &got, 0) && got) all += got;
  DWORD e = GetLastError();
  CloseHandle(f);
  if (all < n) return refuse(UNREADABLE, L"it cannot be read, error", e);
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
  SET(pictured, 0);
  __atomic_and_fetch(&newest, 3, __ATOMIC_SEQ_CST);
  SET(trouble, NOTHING);
  SET(phase, GAME);
  return 1;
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
  if (frames >= EVERY) tell();
}

static void rest(void)
{
  if (!plays) return;
  plays = 0;
  ihu_log(L"[game] waits");
  tell();
  sound_close();
  SET(sounding, 0);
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
    if (w >= WISH_PLAY) {
      unsigned number = (w - WISH_PLAY) % GAMES, of = (w - WISH_PLAY) / GAMES;
      rest();
      nes_emu_close(&nes);
      if (cartridge) { ihu_free(cartridge); cartridge = 0; }
      if (of != list_number || number >= (unsigned)count) refuse(UNREADABLE, L"it is in an older list,", of);
      else if (!insert(games[order[number]].path) && GET(trouble) == UNREADABLE) list();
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
