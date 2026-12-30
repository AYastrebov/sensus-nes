# Changes

Each version says what it was tried on: a car with its IHU version, or the simulator only.

## 0.2.1-beta, 2026-12-30

No car has run this version: tried on a PC only, in a simulator and in an emulation of the head unit.

- A new look, made after the unit's own screens: black with fine lines, shaded buttons and rows, and a dark pad whose buttons turn blue while they are held. Every button is where it was and as large as it was; the one for full screen has a sign instead of a name.
- A new icon: a white line drawing, as the unit's own.
- A long list of games shows how far it is scrolled.

## 0.2.0-beta, 2026-12-30

No car has run this version: tried on a PC only, in a simulator and in an emulation of the head unit.

- Protected against a fault of the unit's own system, which can make an app skip a few instructions after a system call. It closed NES Player in the emulator; whether it happens in a car is not known. The program is a little larger for it.
- The log says which unit it is, an IHU 3.0 or one of the 3.2's kind, by the display driver in its Windows.
- On a unit that is not of the 3.2's kind, the app does not ask the car whether it drives, or for its music output: both calls were only read in a 3.2's firmware. It asks you whether the car is parked, as where the car says nothing, and plays on the unit's default sound output. The list says so, and **Try them** lets the app ask the car after all; **Leave out** takes that back.
- A game goes on where it was left: its place is kept at every pause and when the app is made small or closed, one for each game. **Reset** in the pause begins it anew.
- The memory that a battery kept in a cartridge is kept: at the same moments, and ten seconds after the game has changed it, so that a unit that goes out in the middle of play loses little.
  Both are in `data\saves`, under a number and not the game's name; 500 MB of the disk stay free, as with copies.
- Where the sound output takes neither 44100 nor 48000 samples a second, 22050 is tried: the rate of SensNES and Doom for Sensus, which their authors report from a 3.2.

## 0.1.2-beta, 2026-12-27

Simulator only.

- A game on a stick is no longer hidden by the unit's copy of another game with a number more in its name and the same size ("Ninja" and "Ninja 2"): a numbered name is a copy only if the bytes are the same. **Copy all** no longer takes such a game for copied.
- A USB stick gets only what is new in the log every ten seconds, not the whole log again: writing it all held the thread that draws.
- The app is in a repository of its own, and its view program is the kit's (`kit/host/tile.cpp`), the same for Stopwatch, Files and NES Player. What it does is the same.

## 0.1.1-beta and before

In [sensus-slint](https://github.com/AYastrebov/sensus-slint), at the tag `nes-0.1.1-beta` and the ones before it. Simulator only.
