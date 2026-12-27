/* SPDX-License-Identifier: GPL-2.0-only
 * Does the car drive? From host/car/car.c of the Slint Showcase (sensus-slint, MIT), the part about driving.
 * A listener is a pointer to a table of functions, a destructor first. The calls may come on any thread. What the other entries bring is not
 * logged: some of it may be private. */
#include "app.h"

static volatile int told = -1;
static void other(void *self) { (void)self; }
static void drive(void *self, int level, int restricted) { (void)self; (void)level; __atomic_store_n(&told, (restricted & 0xff) != 0, __ATOMIC_SEQ_CST); }
#define O (void *)other
static void *const table[24] = { O, O, (void *)drive, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O, O };
static const struct { void *const *table; } listener = { table };
static void *(*instance)(void);
static int (*on)(void *, const void *), (*off)(void *, const void *);
static int state;                                        /* 0 not asked, 1 listens, 2 cannot */

void car_listen(void)
{
  if (state) return;
  if (!unit_car_calls()) { state = 2; ihu_log(L"[car] not a unit of the 3.2's kind: it is not asked whether it drives"); return; }
  if (!risk_begins(L"driving")) return;
  state = 2;
  HANDLE m = LoadLibraryW(L"QtVictoriaIF.dll");
  if (!m) ihu_log(L"[car] QtVictoriaIF.dll: error %u", GetLastError());
  else {
    instance = (void *(*)(void))GetProcAddressW(m, L"?GetInstance@QVICIFHUInfo@@SAPAV1@XZ");
    on = (int (*)(void *, const void *))GetProcAddressW(m, L"?AddEventCallback@QVICIFHUInfo@@QAA_NPBVAbstractQVICIFHUInfoCallBack@@@Z");
    off = (int (*)(void *, const void *))GetProcAddressW(m, L"?DeleteEventCallback@QVICIFHUInfo@@QAA_NPBVAbstractQVICIFHUInfoCallBack@@@Z");
    void *o = instance && on && off ? instance() : 0;
    int ok = o ? on(o, &listener) & 0xff : 0;            /* a C++ bool is the low byte only */
    if (ok) state = 1;
    ihu_log(L"[car] listens for driving: %d", ok);
  }
  risk_over(L"driving");
}
void car_unlisten(void)
{
  void *o = state == 1 ? instance() : 0;
  if (o) ihu_log(L"[car] listens no more: %d", off(o, &listener) & 0xff);
  state = 2;
}
int car_drives(void) { return __atomic_load_n(&told, __ATOMIC_SEQ_CST); }
