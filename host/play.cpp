/* SPDX-License-Identifier: GPL-2.0-only
 * When does the game go on? In full screen, on the screen, not paused by the player and not while the car drives. The kit's tile.cpp (MIT) is the
 * view program and calls this at the moments that its tile.h names; game.c plays, screen.c draws the game's picture over the page.
 * The functions page_* get the signals of main.qml: host/page.def. All of this is on Qt's thread. */
#include "tile.h"
#include "app.h"

enum { PAUSE = 1, GO_ON, LEAVE, RESET, PARKED, NOT_PARKED, TRY_CAR, NO_CAR, PLAY };   /* main.qml has all but the last */
static bool paused, driving, running, drawable = true;
static int page = -1, trouble, copied;                   /* what main.qml was told last */
static int mouse_only = -1;                              /* -1 not known */
static int wanted, number, list, asking;                 /* what waits for the car's answer, and what main.qml shows of it */
static DWORD listened_at;
static void set(const char *name, int v) { tile_set(name, v); }
static void want(int what);
static void consider();
static void go();
static void quiet();
static void forget();
static void ask(int n);
static void decide();
static void put_picture();
extern "C" const wchar_t *app_folder(void) { return tile_base(); }

extern "C" void page_pad(int bits, int fingers) { game_pad(running ? bits : 0, fingers); }
extern "C" void page_play(int n, int l)
{
  if (!drawable) return;
  number = n; list = l;
  want(PLAY);
}
extern "C" void page_copy(int number, int list) { quiet(); game_copy(number, list); decide(); }
extern "C" void page_remove(int number, int list) { quiet(); game_remove(number, list); decide(); }
extern "C" void page_act(int what)
{
  if (what == PAUSE) paused = true;
  if (what == GO_ON || what == RESET) want(what);
  if (what == LEAVE) { forget(); game_leave(); }
  if (what == NOT_PARKED) forget();
  /* on a unit that is not of the 3.2's kind. What has been asked in this run stays so: the rest is for the next start */
  if ((what == TRY_CAR || what == NO_CAR) && game_phase() == LIST && unit_allow(what == TRY_CAR)) set("carCalls", unit_car_calls());
  if (what == PARKED && wanted && car_drives() < 0) { ihu_log(L"[car] says nothing of driving; somebody says that it is parked"); go(); }
  decide();
}

/* Do fingers come as touches or as a mouse? main.qml has an area for each, and Qt 5.1's area for touches swallows a mouse */
extern "C" void on_event(int type)
{
  if (type == 194 /* TouchBegin */ && mouse_only != 0) { ihu_log(L"[host] fingers come as touches"); mouse_only = 0; set("mouseOnly", 0); }
  if (type == 2 /* MouseButtonPress */ && mouse_only < 0) { ihu_log(L"[host] fingers come as a mouse: one at a time"); mouse_only = 1; set("mouseOnly", 1); }
}

/* a new picture is drawn as soon as Qt likes; without one there is nothing to do */
static void redraw() { if (game_fresh()) tile_redraw(); }

/* A game goes on only when the car says that it stands or, where it says nothing within a second, when a person does. That is asked each time. */
static void want(int what)
{
  car_listen();                                        /* not before somebody wants to play: were it to end the app, it would else do so at every start */
  if (!listened_at) listened_at = GetTickCount() | 1;
  wanted = what;
  consider();
}
static void consider()
{
  if (!wanted) return;
  int d = car_drives();
  if (d == 0) go();
  else if (d > 0) forget();
  else ask(GetTickCount() - listened_at < 1000 ? 1 : 2);
}
static void go()
{
  int what = wanted;
  forget();
  paused = false;
  if (what == PLAY) {
    quiet();
    game_play(number, list);
  }
  if (what == RESET) game_reset();
  if (tile_place()->state == TILE_HALF) tile_full_screen();
  decide();
}
static void quiet() { trouble = NOTHING; set("trouble", NOTHING); }                    /* the next may be the same one: the page hears of changes only */
static void forget() { wanted = 0; ask(0); }
static void ask(int n) { if (n != asking) { asking = n; set("asking", n); if (n == 2) ihu_log(L"[car] says nothing of driving: is it parked?"); } }

static void look_at_game()
{
  int d = car_drives() == 1, t = drawable ? game_trouble() : 8 /* main.qml: no picture */;
  if (d != driving) {
    driving = d;
    ihu_log(d ? L"[car] drives" : L"[car] stands");
    set("driving", d);
    if (d) paused = true;                              /* and stays so until somebody goes on */
  }
  consider();
  if (t != trouble) { trouble = t; set("trouble", t); }
  int c = game_copied();
  if (c != copied) { copied = c; set("copied", c >> 16); set("toCopy", c & 0xFFFF); }
  const wchar_t *list = game_list();
  if (list) {
    tile_set_text("games", list, (int)ihu_wcslen(list));
    game_list_taken();
  }
  decide();
}

/* Does the game go on? And what does the page show? */
static void decide()
{
  int phase = game_phase(), now;
  bool go = phase == GAME && tile_shown() && tile_place()->state == TILE_FULL && !paused && !driving;
  if (go != running) {
    running = go;
    if (!go) game_pad(0, 0);
    game_run(go);
    tile_fast(go);                                       /* the fast timer of a game */
  }
  now = phase * 4 + (paused ? 2 : 0) + game_has_sound();
  if (now == page) return;
  page = now;
  set("sound", game_has_sound());
  set("paused", paused);
  set("phase", phase);
  put_picture();
  tile_redraw();
}

/* 224 lines of 256 dots, each 8 wide and 7 high as a television shows them: 49/64 as high as wide. main.qml leaves the same room */
static void put_picture()
{
  const TilePlace *p = tile_place();
  bool on = game_phase() == GAME && p->state == TILE_FULL;
  screen_place(p->x, p->y, on ? p->w : 0, p->w * 49 / 64);
}


/* ---- the moments (tile.h) ---- */

extern "C" void on_start(void) { set("unit", unit_kind()); set("carCalls", unit_car_calls()); drawable = screen_load(); game_start(); }
extern "C" void on_draw(void) { screen_draw(); }
extern "C" void on_frame(void) { if (running) redraw(); }
extern "C" void on_fast(void) { if (running) redraw(); }
extern "C" void on_beat(void) { look_at_game(); }
extern "C" void on_placed(const TilePlace *p) { if (p->w > 0) put_picture(); }
extern "C" void on_shown(int shown)
{
  if (!shown) forget();
  if (!shown && game_phase() == GAME) paused = true;     /* it does not jump on when the app is opened again */
  decide();
}
extern "C" void on_end(void) { game_end(); car_unlisten(); }

/* ---- questions to the car: data\asking-WHAT has the version and how often it did not come back from one ---- */

static void risk_file(wchar_t *path, const wchar_t *what) { wsprintfW(path, L"%sdata\\asking-%s", tile_base(), what); }
extern "C" int risk_begins(const wchar_t *what)
{
  wchar_t path[320], had[40] = { 0 }, now[40];
  DWORD n = 0;
  int times = 0;
  risk_file(path, what);
  HANDLE f = CreateFileW(path, GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE) {
    if (!ReadFile(f, had, sizeof had - 2, &n, 0)) n = 0;
    CloseHandle(f);
    wsprintfW(now, L"%s", tile_version());
    int i = 0;
    while (now[i] && had[i] == now[i]) i++;
    if (!now[i] && had[i] == ' ') times = had[i + 1] - '0';
  }
  if (times >= 2) { ihu_log(L"[car] the app ended twice while it asked about %s: it does not ask any more", what); return 0; }
  wsprintfW(now, L"%s %d", tile_version(), times + 1);
  f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE) { WriteFile(f, now, (DWORD)ihu_wcslen(now) * 2, &n, 0); FlushFileBuffers(f); CloseHandle(f); }
  ihu_log(L"[car] asks about %s", what);
  return 1;
}
extern "C" void risk_over(const wchar_t *what) { wchar_t path[320]; risk_file(path, what); DeleteFileW(path); }
