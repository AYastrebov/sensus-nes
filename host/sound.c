/* SPDX-License-Identifier: GPL-2.0-only
 * The game's sound. The car gives its music output to one app at a time: it is asked for when a game goes on, which stops the radio, and left alone as
 * soon as the car gives it to another. That this is the way was learnt from aaayd's Android Auto+; the code is written anew. The second thread only,
 * but for the listener's calls, which may come on any.
 *
 * The output's buffers also give the game its speed: its sound fills one after the other, and has to wait until the next is free. They are all of one
 * size, as in the apps that run in cars; a frame of the game is about one and a half. */
#include "app.h"

typedef struct { WORD tag, channels; DWORD rate, bytes_per_second; WORD block, bits, extra; } Format;
typedef struct Header { char *data; DWORD length, recorded, user; volatile DWORD flags; DWORD loops; struct Header *next; DWORD reserved; } Header;
enum { ANY = 0xFFFFFFFFu, MUSIC = 4, DONE = 1, BUFFERS = 7, FRAMES = 512, STUCK = 1000 };                                 /* 81 ms in all */

static int (*w_open)(HANDLE *, DWORD, const Format *, DWORD, DWORD, DWORD), (*w_close)(HANDLE), (*w_reset)(HANDLE);
static int (*w_prepare)(HANDLE, Header *, unsigned), (*w_unprepare)(HANDLE, Header *, unsigned), (*w_write)(HANDLE, Header *, unsigned);
static short samples[BUFFERS][FRAMES * 2];
static Header header[BUFFERS];
static HANDLE out;
static int rate, at, filled, ready, failed;
static unsigned written, counted, dry, waiting, asked_at;

/* ---- whose the music output is ---- */
static volatile int ours, returned;
static int held, risky;                                  /* the car gave it, and has not heard that we stopped; the first question has not come back yet */
static void other(void *self, int a) { (void)self; (void)a; }
/* the answer may be late: whoever plays without sound looks at `returned` */
static void given(void *self, int a)
{
  (void)self;
  a = (a & 0xff) != 0;
  if (!__atomic_exchange_n(&ours, a, __ATOMIC_SEQ_CST) && a) __atomic_store_n(&returned, 1, __ATOMIC_SEQ_CST);
}
static void taken(void *self, int a) { (void)self; (void)a; __atomic_store_n(&ours, 0, __ATOMIC_SEQ_CST); }
#define O (void *)other
static void *const table[20] = { O, O, O, O, (void *)given, (void *)taken, (void *)given /* it has changed */, O, O, O, O, O, O, O, O, O, O, O, O, O };
static const struct { void *const *table; } listener = { table };
static void *owner, *media;
static int (*ask)(void *), (*stopped)(void *), (*release)(void *), (*device_of)(void *, int, DWORD *);

static void *get(HANDLE dll, const wchar_t *name)
{
  void *p = dll ? (void *)GetProcAddressW(dll, name) : 0;
  if (dll && !p) ihu_log(L"[sound] no %s", name);
  return p;
}

static void find(void)
{
  HANDLE m = LoadLibraryW(L"coredll.dll");
  *(void **)&w_open = get(m, L"waveOutOpen"); *(void **)&w_close = get(m, L"waveOutClose"); *(void **)&w_reset = get(m, L"waveOutReset");
  *(void **)&w_prepare = get(m, L"waveOutPrepareHeader"); *(void **)&w_unprepare = get(m, L"waveOutUnprepareHeader"); *(void **)&w_write = get(m, L"waveOutWrite");
  ready = w_open && w_close && w_reset && w_prepare && w_unprepare && w_write ? 1 : 2;
  if (ready == 2) return;
  if (!unit_car_calls()) { ihu_log(L"[sound] not a unit of the 3.2's kind: the car is not asked for its music output"); return; }
  if (!(m = LoadLibraryW(L"QtVictoriaIF.dll"))) { ihu_log(L"[sound] QtVictoriaIF.dll: error %u, there is nobody to ask", GetLastError()); return; }
  void *(*o)(void), *(*w)(void); int (*listen)(void *, const void *);
  *(void **)&o = get(m, L"?GetInstance@QVICIFResourceStat@@SAPAV1@XZ");
  *(void **)&w = get(m, L"?GetInstance@QVICIFMedia@@SAPAV1@XZ");
  *(void **)&listen = get(m, L"?SetOnEventCallback@QVICIFResourceStat@@QAA_NPAVAbstractQVICIFResourceStatCallBack@@@Z");
  *(void **)&ask = get(m, L"?RequestAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
  *(void **)&stopped = get(m, L"?ReportStoppedOutEntertainment@QVICIFResourceStat@@QBA_NXZ");
  *(void **)&release = get(m, L"?ReleaseAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
  *(void **)&device_of = get(m, L"?GetWaveDeviceId@QVICIFMedia@@QBA_NW4QVICIF_SOUND_WAVE_DEVICE_TYPE@1@PAK@Z");
  if (!o || !w || !listen || !ask || !stopped || !device_of || !risk_begins(L"sound")) return;
  owner = o();
  media = owner ? w() : 0;
  if (!media) owner = 0;
  int heard = owner ? listen(owner, &listener) & 0xff : 0;
  ihu_log(L"[sound] the car's answers are heard: %d", heard);
  if (!heard) owner = 0;
  risky = 1;                                             /* over only when the first output is open: sound_open */
}
static int first_over(int r) { if (risky) risk_over(L"sound"); risky = 0; return r; }

int sound_back(void) { return owner && ours && __atomic_exchange_n(&returned, 0, __ATOMIC_SEQ_CST); }

int sound_open(void)
{
  static const DWORD tries[] = { 44100, 48000, 22050 };      /* the last is what SensNES and Doom for Sensus play at, on a 3.2 (their authors say) */
  DWORD device = ANY;
  int e = 0;
  if (!ready) find();
  if (ready != 1 || failed > 3) return first_over(0);
  if (owner) {
    int said = ours || ask(owner) & 0xff;
    for (int i = 0; said && !ours && i < 25; i++) Sleep(20);
    if (!ours) { ihu_log(L"[sound] asked the car for its sound: %d, but it is another's", said); return first_over(0); }
    __atomic_store_n(&returned, 0, __ATOMIC_SEQ_CST);
    if (!(device_of(media, MUSIC, &device) & 0xff)) device = ANY;
  }
  for (int i = 0; i < 3; i++) {
    Format f = { 1, 2, tries[i], tries[i] * 4, 4, 16, 0 };
    e = w_open(&out, device, &f, 0, 0, 0);
    ihu_log(L"[sound] waveOutOpen, device %d, %u a second: %d (0 is good)", (int)device, tries[i], e);
    if (!e) { rate = (int)tries[i]; break; }
  }
  first_over(0);
  if (e) { out = 0; failed++; return 0; }
  held = owner != 0;
  for (int i = 0; i < BUFFERS; i++) {
    memset(&header[i], 0, sizeof header[i]);
    header[i].data = (char *)samples[i];
    header[i].length = sizeof samples[i];
    if ((e = w_prepare(out, &header[i], sizeof header[i]))) { ihu_log(L"[sound] waveOutPrepareHeader: %d", e); failed++; sound_close(); return 0; }
    header[i].flags |= DONE;                             /* free */
  }
  at = filled = 0; written = counted = dry = waiting = 0;
  asked_at = GetTickCount();
  return rate;
}

/* 0: the output cannot go on */
static int wait_for(Header *h)
{
  DWORD t = GetTickCount();
  while (!(h->flags & DONE)) {
    if (owner && !ours) break;
    if (GetTickCount() - t > STUCK) { ihu_log(L"[sound] the output takes nothing any more"); failed = 9; return 0; }
    Sleep(1);
  }
  if (owner && !ours) { ihu_log(L"[sound] the car gives its sound to another"); return 0; }
  return 1;
}

int sound_put(const short *stereo, int frames)
{
  if (!out) return 0;
  while (frames > 0) {
    Header *h = &header[at];
    int n = FRAMES - filled, busy = 0, e;
    if (!filled && !wait_for(h)) { sound_close(); return 0; }
    if (n > frames) n = frames;
    memcpy(h->data + filled * 4, stereo, (size_t)n * 4);
    stereo += n * 2; frames -= n; filled += n;
    if (filled < FRAMES) break;
    filled = 0;
    for (int i = 0; i < BUFFERS; i++) busy += !(header[i].flags & DONE);
    if (written >= BUFFERS && !busy) dry++;
    written++; counted++;
    waiting += (unsigned)busy;
    h->flags &= ~(DWORD)DONE;
    if ((e = w_write(out, h, sizeof *h))) { ihu_log(L"[sound] waveOutWrite: %d", e); h->flags |= DONE; failed++; sound_close(); return 0; }
    at = (at + 1) % BUFFERS;
  }
  if (owner && ours && GetTickCount() - asked_at > 1000) { ask(owner); asked_at = GetTickCount(); }                      /* as Android Auto+ does while it plays; not when another has just got it: that would take it back */
  return 1;
}

void sound_close(void)
{
  if (!out) return;
  w_reset(out);                                          /* the buffers are ours again */
  for (int i = 0; i < BUFFERS; i++) w_unprepare(out, &header[i], sizeof header[i]);
  int e = w_close(out), told = held && !ours ? stopped(owner) & 0xff : -1;
  ihu_log(L"[sound] closed: %d, the car is told that it was stopped: %d", e, told);
  out = 0;
  if (!ours) held = 0;
}

/* Nothing plays. The unit's own Qt5Multimedia.dll asks for the output and releases it by the same two calls. Where that cannot be done, the car
 * at least hears of it when it takes the output back. A late "yes" to a question from before the pause is given back too. */
void sound_idle(void)
{
  static int before, never;
  static DWORD at_last;
  if (!owner || out) return;
  if (ours && release && !never && (!before || GetTickCount() - at_last > 1000)) {
    int first = !before;
    if (first && !risk_begins(L"sound-back")) { never = 1; return; }
    before = 1; at_last = GetTickCount(); held = 0;
    __atomic_store_n(&ours, 0, __ATOMIC_SEQ_CST);
    int r = release(owner) & 0xff;
    if (first) risk_over(L"sound-back");
    ihu_log(L"[sound] the output is given back: %d", r);
  } else if (held && !ours) { held = 0; ihu_log(L"[sound] the car is told that it was stopped: %d", stopped(owner) & 0xff); }
}

void sound_numbers(unsigned *n, unsigned *delay)
{
  *n = dry;
  *delay = counted ? waiting * FRAMES / counted * 1000 / (unsigned)rate : 0;
  dry = waiting = counted = 0;
}
