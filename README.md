# NES Player

Plays games for the Nintendo Entertainment System from a USB stick, or copied from one to the unit, on Volvo Sensus head units (IHU). **No car has run it yet:** it was tried on a PC only, in a simulator and in an emulation of the head unit. **0.2.1-beta, described here, also keeps your place in a game and its battery saves; 0.1.2-beta does not.**
It is not affiliated with Nintendo, and has no games in it.

**[A short tour is on its page](https://ayastrebov.github.io/sensus-nes/).**

> [!CAUTION]
> Unofficial software can permanently damage a head unit. You use this at your own risk, and only while parked.

| ![The games](images/nes-list.png) | ![A game](images/nes-game.png) | ![Pause](images/nes-pause.png) |
|---|---|---|
| The games on the unit and on a stick | A game, with its pad | Pause |

The game shown is [Thwaite](https://github.com/pinobatch/thwaite-nes) by Damian Yerrick (GPL 3.0 or later). The pictures are from the unit's own system in an emulator.

## How to use it

1. Put `.nes` files that you may use on a USB stick, at its top or in folders, up to six deep. Unpack zip files first.
2. Open **NES Player** and tap a game. It goes to full screen, for the pad needs the room.
3. **Copy** beside a game, or **Copy all** in full screen, puts it on the unit's hard disk: from then on it is there without the stick. **Remove** deletes that copy, never a file on a stick.
4. **Pause** has **Go on**, **Reset** (the console's button) and **Other game**.
5. A game goes on where you left it, the next time you tap it. **Reset** in the pause begins it anew.

A thumb between A and B holds both. The stick may be pulled out once a game runs.

Copies are in `data\games` in the app's folder: updates keep them, removing the app may delete them. 500 MB of the disk stay free. A game with the name and size of one on the unit is listed once.

**What a game keeps** is in `data\saves` beside them, never on a stick: the place you left it at, written at every pause and when the app is made small or closed, and the memory that
a battery kept in its cartridge (the progress of games like Zelda), written then too and ten seconds after the game has changed it. The copy on the unit and the same file on a stick
share them. There is one place for each game and no way yet to choose among several. A game that is ended by the unit going out in the middle of play keeps its battery, not its place.
This is new in 0.2.0-beta; 0.1.2-beta keeps nothing.

The game waits while the app is a small tile or hidden, and as soon as the unit says that the car drives. Afterwards it waits for **Go on**.
**If the unit does not say whether the car drives, the app asks you each time.** It then cannot stop a game by itself when you set off.

During a game it has the car's music output, so the radio stops; in a pause the output is given back. If another source takes the sound, the game goes on without.

**On an IHU 3.0**, or a unit the app does not know, it does not ask the car whether it drives or for its music output: those calls were only read in the firmware of a 3.2. It asks you each time whether the car is parked, and plays on the unit's default sound output, which may not be heard. The list says so at its foot; **Try them** there lets the app ask the car as on a 3.2, at the latest from its next start. Nobody has tried either way in a car. This is new in 0.2.0-beta.

## What it does not do

- There is one place for each game, not several to choose from. 0.1.2-beta keeps nothing: no place, and no battery of a cartridge.
- No second pad, light gun or USB gamepad. Games for European consoles run at the American speed.
- At most 2000 games are shown; the page says so if there are more.
- The first and last 8 of the picture's 240 lines are left out, as on a television.

## What a car has to show

After a few minutes of play, the log says it: `NESPlayer.log` on a USB stick, or `\HDD3\homebrew\logs\NESPlayer`. It never has the name of a file.

| Question | In the log |
|---|---|
| Does the unit report several fingers? | `most fingers at once: 2` or more, after holding two buttons |
| Is it fast enough? | `600 frames in 9983 ms` is right; `a frame takes` must stay well under 16000 us; `drawn` near 600 is smooth |
| Is there sound? | `waveOutOpen ... 0`, and `ran out 0 times`; whether it is heard, only a person can tell |
| Does it know that the car drives? | `[car] listens for driving: 1`, then `[car] drives`; `says nothing of driving` if not |
| How does the unit report a finger? | `fingers come as touches`, or `as a mouse`: then only one at a time |
| Does the radio come back in a pause? | `the output is given back: 1`, and listen |

## Install

With [Homebrew](https://github.com/aaayd/SPAppstore) on the unit: **Repositories**, **Add repository**, type `AYastrebov/sensus-apps`, **Add**. Then **Apps**, **NES Player**, **Install**, while parked. That is 0.1.2-beta. For 0.2.1-beta, first choose `beta` with the **Branch** button under the repository. It is listed for the IHU 3.2.
It has no games in it: you need `.nes` files that you may use, on a USB stick.
The package of each version is also on the [releases](../../releases) page, as the zip that Homebrew takes; there is no file for a USB stick. [What changed in each version](CHANGELOG.md).
Read [what to know first](https://github.com/AYastrebov/sensus-apps#readme), above all with an IHU 3.0 or 3.1.

## Building

On Linux, with clang, lld, llvm, make, Python 3 and uv. The view program, the build and the simulator are [sensus-kit](https://github.com/AYastrebov/sensus-kit), pinned in `kit/`:

```sh
git clone --recursive https://github.com/AYastrebov/sensus-nes
make                               # build/pkg, the package
make test                          # 48 PASS lines, about a minute; ONLY="page a9" for some
make dist                          # the package as a zip
```

`host/game.c` is the second thread, which reads the stick and plays; `host/sound.c` gives the sound away and thereby sets the speed; `host/screen.c` draws; `host/play.cpp` decides when a game goes on, and the kit's `kit/host/tile.cpp` is the program
around them; `qml/` is the page. The tests play a cartridge of their own, `tests/cartridge.py`.

## Licence

[GPL-2.0](LICENSE), because of the emulator, with [other people's parts](THIRD-PARTY.md). So it must not share a program with Slint, which is used here under GPL-3.0.
