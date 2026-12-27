/* SPDX-License-Identifier: GPL-2.0-only
 * The parts of the app. Two threads: the first is Qt's (the kit's tile.cpp, play.cpp, screen.c), the second reads the sticks, plays the game and gives its sound away
 * (game.c, sound.c), so that a sick stick or a sound output that hangs cannot stop the screen. */
#pragma once
#include <ihu/ihu.h>
#include "log.h"
#ifdef __cplusplus
extern "C" {
#endif

/* game.c; all but game_picture and game_thread for the first thread. It also keeps what a game is to keep, in data\saves: nobody else has to ask for that */
enum { PICTURE_W = 256, PICTURE_H = 224 };               /* of 240 lines: a television did not show the first and last eight, and games leave rubbish there */
enum { LIST, LOADING, GAME, COPYING };                   /* game_phase */
enum { NOTHING, UNREADABLE, TOO_LARGE, NOT_NES, UNSUPPORTED, DAMAGED, NO_MEMORY, NO_THREAD, NO_ROOM = 9, NOT_WRITTEN, LEFT_OUT };   /* game_trouble; 8 is play.cpp's */
int game_start(void);
void game_play(int number, int list);                    /* the number in that list */
void game_copy(int number, int list);                    /* from a stick to the unit; -1: all of them. Whatever is wished next ends it */
void game_remove(int number, int list);                  /* the unit's copy */
int game_copied(void);                                   /* done << 16 | of how many */
void game_leave(void);                                   /* back to the list */
void game_reset(void);                                   /* the console's button */
void game_run(int on);                                   /* else it waits */
void game_pad(int bits, int fingers);                    /* 1 A, 2 B, 4 Select, 8 Start, 16 up, 32 down, 64 left, 128 right */
int game_phase(void);
int game_trouble(void);
int game_has_sound(void);
const wchar_t *game_list(void);                          /* a new list, or 0: its number, then for each game its name, its folder, and 1 if it is on the unit, with tabs between; a line each. game_list_taken() when read */
void game_list_taken(void);
int game_fresh(void);                                    /* there is a picture that was not drawn */
const unsigned short *game_picture(int *fresh);          /* RGB565; 0 before the first */
void game_end(void);

/* sound.c; for the second thread */
int sound_open(void);                                    /* samples a second, or 0: there is no sound now */
int sound_put(const short *stereo, int frames);          /* waits for room, and so gives the game its speed; 0: the sound is over */
int sound_back(void);                                    /* the car has given it to us again */
void sound_close(void);
void sound_idle(void);                                    /* again and again while nothing plays: the radio gets the output back */
void sound_numbers(unsigned *dry, unsigned *delay);      /* since the last question: how often it ran out, and the mean ms of sound that was waiting */

/* screen.c */
int screen_load(void);
void screen_place(int x, int y, int w, int h);           /* w 0: nothing is drawn */
void screen_draw(void);
unsigned screen_drawn(void);                             /* new pictures since the last question */

/* car.c */
void car_listen(void);
void car_unlisten(void);
int car_drives(void);                                    /* -1 not known, 0 no, 1 yes */

/* play.cpp. A question to the car that no unit has answered yet may end the program. It is written down before; after two that did, this version does not ask again. */
int risk_begins(const wchar_t *what);                    /* 0: do not */
void risk_over(const wchar_t *what);
const wchar_t *app_folder(void);                         /* with \ at the end; data\ in it is ours to write */
#ifdef __cplusplus
}
#endif
