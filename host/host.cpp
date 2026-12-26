/* SPDX-License-Identifier: GPL-2.0-only
 * The view program of a tile app on the unit: QtArbiter starts it, it opens a see-through Qt window over the whole
 * screen, answers the HMI, and tells qml/main.qml where to draw. The app itself is that QML file.
 *
 * It is the host of apps/files (MIT), with the game's picture drawn over the page: game.c plays, screen.c draws, and here it is decided when the game
 * goes on: in full screen, on the screen, not paused by the player and not while the car drives. */
#include "qt51.h"
enum { SCREEN_W = 768, SCREEN_H = 1024 };

void operator delete(void *) noexcept {}                 /* Qt objects here live as long as the process */
void operator delete(void *, unsigned int) noexcept {}

static wchar_t g_dir[260], g_base[260];                  /* "\HDD3\Qt\0x000000BB\app\" and the folder above it */
#define LOG_NAME L"NESPlayer"                         /* the folder of its logs, and their name on a USB stick */
#include "app.h"
#include "guard.h"
extern "C" const wchar_t *app_folder(void) { return g_base; }
static QString text(const wchar_t *s) { return QString::fromWCharArray((const ushort_t *)s, (int)ihu_wcslen(s)); }

/* ---- IVIExtension.dll, the app's side of the HMI. Loaded while running: where it is missing, the log says so. ---- */

static struct {
  void (*construct)(void *);
  void (*will_done)(const void *, int);
  void (*did_done)(const void *, int);
  void (*full_screen)(const void *);
  void (*describe)(void *, void *name, void *spoken, void *icon, int slider, unsigned, unsigned, unsigned, int);
} ivi;
class SystemUi { public: Layout layout() const; };       /* only to get a method call that returns a struct */
typedef Layout (SystemUi::*LayoutFn)() const;
static LayoutFn ivi_layout;
static void *sysui;

static bool load_ivi()
{
  HANDLE dll = LoadLibraryW(L"IVIExtension.dll");
  if (!dll) { ihu_log(L"[host] IVIExtension.dll: error %u", GetLastError()); return false; }
  void *layout = 0;
  const struct { void **to; const wchar_t *name; } want[] = {
    { (void **)&ivi.construct, L"??0QIVIBuiltInSystemUI@@QAA@XZ" },
    { &layout, L"?getWidgetAttribute@QIVIBuiltInSystemUI@@QBA?AUSystemUI_LayoutInfo@@XZ" },
    { (void **)&ivi.will_done, L"?reportWillSetWidgetStateCompleted@QIVIBuiltInSystemUI@@QBAXW4PausingResult@1@@Z" },
    { (void **)&ivi.did_done, L"?reportDidSetWidgetStateCompleted@QIVIBuiltInSystemUI@@QBAXW4DrawingResult@1@@Z" },
    { (void **)&ivi.full_screen, L"?requestFullScreenView@QIVIBuiltInSystemUI@@QBAXXZ" },
    { (void **)&ivi.describe, L"?registerAppDescriptions@QIVIBuiltInSystemUI@@QAAXVQString@@00W4SliderType@1@III_N@Z" },
  };
  for (unsigned i = 0; i < sizeof want / sizeof *want; i++)
    if (!(*want[i].to = GetProcAddressW(dll, want[i].name))) { ihu_log(L"[host] IVIExtension.dll has no %s", want[i].name); return false; }
  static_assert(sizeof ivi_layout == sizeof layout, "a plain method pointer");
  memcpy(&ivi_layout, &layout, sizeof layout);
  sysui = ihu_alloc(1024);                               /* the real object is far smaller */
  ivi.construct(sysui);
  return true;
}

/* The collapsed tile shows a name and picture that the app gives. The unit would draw them over the open app too, so
 * there they are cleared. The called function takes over the three strings and frees them. */
static void describe(bool collapsed)
{
  wchar_t icon[300];
  void *s[3];
  wsprintfW(icon, L"%stile.png", g_dir);
  new (&s[0]) QString(text(collapsed ? L"NES Player" : L""));
  new (&s[1]) QString(text(L""));
  new (&s[2]) QString(text(collapsed ? icon : L""));
  ivi.describe(sysui, &s[0], &s[1], &s[2], 0, 0, 0, 0, 0);
}

/* ---- the object that gets Qt's signals ---- */

/* What moc would write for the ten slots. */
#define NAMES "TileShell\0onWill\0\0onDid\0onDraw\0onFrame\0onFull\0onPad\0onPlay\0onAct\0onCopy\0onRemove"
#define ENTRY(i, at, n) { -1, n, 0, 12 * 16 - i * 16 + at }
static const struct { QByteArrayData d[12]; char s[sizeof NAMES]; } tile_strings = {
  { ENTRY(0, 0, 9), ENTRY(1, 10, 6), ENTRY(2, 17, 0), ENTRY(3, 18, 5), ENTRY(4, 24, 6), ENTRY(5, 31, 7), ENTRY(6, 39, 6), ENTRY(7, 46, 5), ENTRY(8, 52, 6),
    ENTRY(9, 59, 5), ENTRY(10, 65, 6), ENTRY(11, 72, 8) }, NAMES };
static const unsigned tile_data[] = {
  7, 0, 0, 0, 10, 14, 0, 0, 0, 0, 0, 0, 0, 0,             /* revision, class; 10 methods at 14; nothing else */
  1, 0, 64, 2, 0x0a,  3, 0, 65, 2, 0x0a,  4, 0, 66, 2, 0x0a,  5, 0, 67, 2, 0x0a,  6, 0, 68, 2, 0x0a,
  7, 2, 69, 2, 0x0a,  8, 2, 74, 2, 0x0a,  9, 1, 79, 2, 0x0a,  10, 2, 82, 2, 0x0a,  11, 2, 87, 2, 0x0a,
  43, 43, 43, 43, 43,                                    /* all return void */
  43, 2, 2, 2, 2,  43, 2, 2, 2, 2,  43, 2, 2,  43, 2, 2, 2, 2,  43, 2, 2, 2, 2,      /* two ints, but one for onAct, all unnamed */
  0 };
static void tile_metacall(QObject *o, QMetaObject::Call c, int id, void **a);
extern const QMetaObject *const object_meta __asm__("__imp_?staticMetaObject@QObject@@2UQMetaObject@@B");
static QMetaObject tile_meta = { 0, &tile_strings, tile_data, tile_metacall, 0, 0 };

enum { COLLAPSED = 2, TILE = 3, FULL = 4 };              /* Layout.state */

class TileShell : public QObject {
public:
  explicit TileShell(QQuickView *v) : QObject(0), view(v), last(), shown(false), changing(false), described(0), frames(0), beats(0), settle(0), blank(0), timer(0), beat_at(0), paused(false), driving(false), running(false), page(-1), trouble(0), copied(0), mouse_only(-1), wanted(0), number(0), list(0), asking(0), listened_at(0), drawable(true) {}
  const QMetaObject *metaObject() const override { return &tile_meta; }
  int qt_metacall(QMetaObject::Call c, int id, void **a) override
  {
    id = QObject::qt_metacall(c, id, a);
    if (id >= 0 && c == QMetaObject::InvokeMetaMethod) { if (id < 10) tile_metacall(this, c, id, a); id -= 10; }
    return id;
  }

  /* A change of place begins, or only a swipe: agree, and stay visible until it is known how it ends. */
  void onWill() { changing = true; described = 0; settle = SETTLE; ivi.will_done(sysui, 1 /* no capture */); }
  /* It is done. Answer at once: waiting for a new frame leaves the unit's spinner up. */
  void onDid() { changing = false; look(); ivi.did_done(sysui, 0 /* drawn */); settle = SETTLE; }
  void onDraw() { screen_draw(); }
  void onFrame() { if (!frames++) ihu_log(L"[host] first frame"); if (running) redraw(); }
  void onFull() { ihu_log(L"[host] asking for full screen"); if (sysui) ivi.full_screen(sysui); }

  void onPad(int bits, int fingers) { game_pad(running ? bits : 0, fingers); }
  void onPlay(int number, int list)
  {
    if (!drawable) return;
    this->number = number; this->list = list;
    want(PLAY);
  }
  void onCopy(int number, int list) { quiet(); game_copy(number, list); decide(); }
  void onRemove(int number, int list) { quiet(); game_remove(number, list); decide(); }
  enum { PAUSE = 1, GO_ON, LEAVE, RESET, PARKED, NOT_PARKED, PLAY };               /* main.qml has all but the last */
  void onAct(int what)
  {
    if (what == PAUSE) paused = true;
    if (what == GO_ON || what == RESET) want(what);
    if (what == LEAVE) { forget(); game_leave(); }
    if (what == NOT_PARKED) forget();
    if (what == PARKED && wanted && car_drives() < 0) { ihu_log(L"[car] says nothing of driving; somebody says that it is parked"); go(); }
    decide();
  }

  /* Do fingers come as touches or as a mouse? main.qml has an area for each, and Qt 5.1's area for touches swallows a mouse */
  bool eventFilter(QObject *, QEvent *e) override
  {
    int type = *reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(e) + 8);
    if (type == 194 /* TouchBegin */ && mouse_only != 0) { ihu_log(L"[host] fingers come as touches"); mouse_only = 0; set("mouseOnly", 0); }
    if (type == 2 /* MouseButtonPress */ && mouse_only < 0) { ihu_log(L"[host] fingers come as a mouse: one at a time"); mouse_only = 1; set("mouseOnly", 1); }
    return false;
  }

  void begin()
  {
    if (sysui) look();
    else { Layout all = { 0, 0, SCREEN_W, SCREEN_H, 0, 0, FULL }; put(all); }
    drawable = screen_load();
    game_start();
    settle = SETTLE;
    startTimer(20, Qt::CoarseTimer);
  }

  /* The unit has closed the app */
  void end() { ihu_log(L"[host] closed"); game_end(); car_unlisten(); }

protected:
  void timerEvent(QTimerEvent *) override
  {
    if (running) redraw();
    if (GetTickCount() - beat_at < 18) return;           /* the fast timer of a game: the rest is for every 20 ms */
    beat_at = GetTickCount();
    beats++;
    if (settle > 0) {                                    /* the unit may settle the place a little after its signal */
      settle--;
      if (settle % 12 == 0 && sysui) look();
      if (shown && !frames && ++blank % 100 == 0) {      /* shown for two seconds, nothing drawn: show it again */
        ihu_log(L"[host] nothing drawn yet, showing the window again");
        view->as<QWindow>()->hide();
        view->as<QWindow>()->show();
        if (blank < 500) settle = SETTLE;
      }
    }
    if (beats % 500 == 50) log_news();                  /* every ten seconds */
    if (beats % 50 == 0) guard_beat();
    look_at_game();
  }

private:
  /* a new picture is drawn as soon as Qt likes; without one there is nothing to do */
  void redraw() { if (game_fresh()) view->as<QQuickWindow>()->update(); }

  /* A game goes on only when the car says that it stands or, where it says nothing within a second, when a person does. That is asked each time. */
  void want(int what)
  {
    car_listen();                                        /* not before somebody wants to play: were it to end the app, it would else do so at every start */
    if (!listened_at) listened_at = GetTickCount() | 1;
    wanted = what;
    consider();
  }
  void consider()
  {
    if (!wanted) return;
    int d = car_drives();
    if (d == 0) go();
    else if (d > 0) forget();
    else ask(GetTickCount() - listened_at < 1000 ? 1 : 2);
  }
  void go()
  {
    int what = wanted;
    forget();
    paused = false;
    if (what == PLAY) {
      quiet();
      game_play(number, list);
    }
    if (what == RESET) game_reset();
    if (last.state == TILE) onFull();
    decide();
  }
  void quiet() { trouble = NOTHING; set("trouble", NOTHING); }                    /* the next may be the same one: the page hears of changes only */
  void forget() { wanted = 0; ask(0); }
  void ask(int n) { if (n != asking) { asking = n; set("asking", n); if (n == 2) ihu_log(L"[car] says nothing of driving: is it parked?"); } }

  void look_at_game()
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
      QObject *root = reinterpret_cast<QObject *>(view->rootObject());
      if (root) root->setProperty("games", QVariant(text(list)));
      game_list_taken();
    }
    decide();
  }

  /* Does the game go on? And what does the page show? */
  void decide()
  {
    int phase = game_phase(), now;
    bool go = phase == GAME && shown && last.state == FULL && !paused && !driving;
    if (go != running) {
      running = go;
      if (!go) game_pad(0, 0);
      game_run(go);
      if (go) timer = startTimer(5, Qt::PreciseTimer);
      else if (timer) { killTimer(timer); timer = 0; }
    }
    now = phase * 4 + (paused ? 2 : 0) + game_has_sound();
    if (now == page) return;
    page = now;
    set("sound", game_has_sound());
    set("paused", paused);
    set("phase", phase);
    put_picture();
    view->as<QQuickWindow>()->update();
  }

  /* 224 lines of 256 dots, each 8 wide and 7 high as a television shows them: 49/64 as high as wide. main.qml leaves the same room */
  void put_picture()
  {
    bool on = game_phase() == GAME && last.state == FULL;
    screen_place(place.x, place.y, on ? place.w : 0, place.w * 49 / 64);
  }

  void set(const char *name, int v)
  {
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (root) root->setProperty(name, QVariant(v));
  }

  enum { SETTLE = 300 };                                 /* beats: six seconds */

  void look()
  {
    SystemUi *ui = reinterpret_cast<SystemUi *>(sysui);
    Layout l = (ui->*ivi_layout)();
    int now = l.state == COLLAPSED ? 1 : 2;
    if (described != now) { described = now; describe(now == 1); }
    if (changing && l.state != TILE && l.state != FULL) return;
    put(l);
  }

  void put(const Layout &l)
  {
    bool visible = (l.state == TILE || l.state == FULL) && l.w > 0 && l.h > 0;
    if (memcmp(&l, &last, sizeof l)) {
      last = l;
      ihu_log(L"[host] place %d,%d %d x %d, free from %d,%d, state %u", l.x, l.y, l.w, l.h, l.free_x, l.free_y, l.state);
      if (visible) {
        place = l;
        int banner = 0;                                  /* there the unit takes the touches: room for a title */
        if (l.state == TILE && l.free_y > l.y && l.free_y < l.y + l.h) { banner = l.free_y - l.y; place.y += banner; place.h -= banner; }
        if (place.w > SCREEN_W) place.w = SCREEN_W;
        if (place.h > SCREEN_H) place.h = SCREEN_H;
        set("placeX", place.x);
        set("placeY", place.y);
        set("placeWidth", place.w);
        set("placeHeight", place.h);
        set("banner", banner);
        set("full", l.state == FULL);
        put_picture();
      }
    }
    if (visible == shown) return;
    shown = visible;
    ihu_log(shown ? L"[host] shown" : L"[host] hidden");
    if (!shown) forget();
    if (!shown && game_phase() == GAME) paused = true;     /* it does not jump on when the app is opened again */
    decide();
    if (!shown) { view->as<QWindow>()->hide(); return; }
    view->as<QWindow>()->show();
    view->as<QWindow>()->requestActivate();
  }

  QQuickView *view;
  Layout last, place;
  bool shown, changing;
  int described;                                         /* the tile's text: 0 to be given, 1 given, 2 cleared */
  unsigned frames, beats;
  int settle, blank;
  int timer;                                             /* the fast one, while a game goes on */
  DWORD beat_at;
  bool paused, driving, running;
  int page, trouble, copied;                             /* what main.qml was told last */
  int mouse_only;                                        /* -1 not known */
  int wanted, number, list, asking;                      /* what waits for the car's answer, and what main.qml shows of it */
  DWORD listened_at;
  bool drawable;
};

static void tile_metacall(QObject *o, QMetaObject::Call c, int id, void **a)
{
  TileShell *t = static_cast<TileShell *>(o);
  if (c != QMetaObject::InvokeMetaMethod) return;
  switch (id) {
    case 0: t->onWill(); break;
    case 1: t->onDid(); break;
    case 2: t->onDraw(); break;
    case 3: t->onFrame(); break;
    case 4: t->onFull(); break;
    case 5: t->onPad(*(int *)a[1], *(int *)a[2]); break;
    case 6: t->onPlay(*(int *)a[1], *(int *)a[2]); break;
    case 7: t->onAct(*(int *)a[1]); break;
    case 8: t->onCopy(*(int *)a[1], *(int *)a[2]); break;
    case 9: t->onRemove(*(int *)a[1], *(int *)a[2]); break;
  }
}

static void link(void *from, const char *signal, TileShell *to, const char *slot)
{
  /* "2" and "1" are what Qt's SIGNAL and SLOT macros put in front */
  QMetaObject::Connection c = QObject::connect(reinterpret_cast<QObject *>(from), signal, to, slot, Qt::AutoConnection);
  if (!c.d) {
    wchar_t w[64];
    int i = 0;
    for (; signal[i] && i < 63; i++) w[i] = signal[i];
    w[i] = 0;
    ihu_log(L"[host] NOT connected: %s", w);
  }
}

/* ---- questions to the car: data\asking-WHAT has the version and how often it did not come back from one ---- */

static void risk_file(wchar_t *path, const wchar_t *what) { wsprintfW(path, L"%sdata\\asking-%s", g_base, what); }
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
    wsprintfW(now, L"%s", VERSION);
    int i = 0;
    while (now[i] && had[i] == now[i]) i++;
    if (!now[i] && had[i] == ' ') times = had[i + 1] - '0';
  }
  if (times >= 2) { ihu_log(L"[car] the app ended twice while it asked about %s: it does not ask any more", what); return 0; }
  wsprintfW(now, L"%s %d", VERSION, times + 1);
  f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE) { WriteFile(f, now, (DWORD)ihu_wcslen(now) * 2, &n, 0); FlushFileBuffers(f); CloseHandle(f); }
  ihu_log(L"[car] asks about %s", what);
  return 1;
}
extern "C" void risk_over(const wchar_t *what) { wchar_t path[320]; risk_file(path, what); DeleteFileW(path); }

static void on_qt_message(QtMsgType kind, const QMessageLogContext &, const QString &s) { ihu_log(L"[qt %d] %s", (int)kind, (const wchar_t *)s.utf16()); }

/* ---- start ---- */

/* QtArbiter passes the ID of this run and the package ID. Qt reads them to register the process with the unit, so they
 * must reach it; CE leaves the program's name out of the command line, and it is put back in front. */
static char *g_argv[18];
static int g_argc;
static void read_arguments()
{
  static char buf[1200];
  int o = 0;
  bool quoted = false;
  g_argv[g_argc++] = buf;
  const char *name = "nes.exe";
  while ((buf[o++] = *name++)) {}
  for (const wchar_t *c = ihu_cmdline; c && *c && g_argc < 17 && o < 1190;) {
    if (*c == ' ' || *c == '\t') { c++; continue; }
    g_argv[g_argc++] = buf + o;
    for (; *c && o < 1190 && (quoted || (*c != ' ' && *c != '\t')); c++) {
      if (*c == '"') quoted = !quoted;
      else buf[o++] = *c < 128 ? (char)*c : '?';
    }
    buf[o++] = 0;
  }
}

extern "C" int ihu_main(void)
{
  wchar_t path[320];
  int n = (int)GetModuleFileNameW(0, g_dir, 260);
  while (n > 0 && g_dir[n - 1] != L'\\') n--;
  g_dir[n] = 0;
  for (n--; n > 0 && g_dir[n - 1] != L'\\'; n--) {}
  for (int i = 0; i < n; i++) g_base[i] = g_dir[i];
  wsprintfW(path, L"%sdata", g_base);
  CreateDirectoryW(path, 0);
  if (guard_holds()) {                                   /* before anything that could fail; the logs of the failure stay */
    log_start(g_base, LOG_NAME, L"held");
    ihu_log(L"[guard] the last %d starts right after the unit's own ended early: staying out of the way until the unit has run for five minutes", (int)GUARD_TRIES);
    log_to_sticks();
    return guard_wait();
  }
  log_start(g_base, LOG_NAME, L"view");
  crash_watch(VERSION);
  ihu_log(L"[host] NES Player %s in %s, arguments: %s", VERSION, g_dir, ihu_cmdline ? ihu_cmdline : L"");
  read_arguments();

  qInstallMessageHandler(on_qt_message);
  new (ihu_alloc(1024)) QGuiApplication(g_argc, g_argv, 0x050100);
  QQuickView *view = new (ihu_alloc(1024)) QQuickView(0);
  view->setResizeMode(QQuickView::SizeRootObjectToView);
  view->as<QWindow>()->resize(SCREEN_W, SCREEN_H);
  view->as<QQuickWindow>()->setColor(QColor(Qt::transparent));

  bool hmi = load_ivi();
  tile_meta.superdata = object_meta;
  TileShell *shell = new (ihu_alloc(sizeof(TileShell) + 64)) TileShell(view);
  link(view, "2afterRendering()", shell, "1onDraw()");
  link(view, "2frameSwapped()", shell, "1onFrame()");
  view->as<QObject>()->installEventFilter(shell);
  if (hmi) {
    link(sysui, "2notifyWillSetWidgetState()", shell, "1onWill()");
    link(sysui, "2notifyDidSetWidgetState()", shell, "1onDid()");
  } else sysui = 0;
  wsprintfW(path, L"%sqml\\main.qml", g_dir);
  view->setSource(QUrl::fromLocalFile(text(path)));
  if (view->rootObject()) {
    link(view->rootObject(), "2wantsFullScreen()", shell, "1onFull()");
    link(view->rootObject(), "2pad(int,int)", shell, "1onPad(int,int)");
    link(view->rootObject(), "2play(int,int)", shell, "1onPlay(int,int)");
    link(view->rootObject(), "2act(int)", shell, "1onAct(int)");
    link(view->rootObject(), "2copy(int,int)", shell, "1onCopy(int,int)");
    link(view->rootObject(), "2remove(int,int)", shell, "1onRemove(int,int)");
  } else ihu_log(L"[host] main.qml did not load");
  shell->begin();
  ihu_log(L"[host] running");
  int code = QGuiApplication::exec();
  shell->end();
  guard_clear();                                         /* the unit has closed the app, or it has closed itself: no failure */
  return code;
}
