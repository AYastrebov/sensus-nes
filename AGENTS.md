# NES Player

A tile app for Volvo Sensus head units (IHU): Windows CE 7 on ARM, Qt 5.1.0, 768x1024 portrait. PackageID `0x000000BB`: never change it.
**Read `kit/AGENTS.md` first**: the kit (`kit/`, a pinned submodule of sensus-kit) has the view program, the build, the simulator, and the rules that keep a unit working. They hold here.

## Layout

- `qml/main.qml`: the page. `import QtQuick 2.0` and ES5 only. `Button.qml` here replaces the kit's. The look follows the unit's own screens: `icons/draw.py` draws the icons and the surfaces (`qml/pics`), each as high as what it is for; only the width may be stretched, or the fine lines blur. No old reserved word (`long`, `int`, `final`, ...) as a name: the unit's Qt then does not load the page, the PC's does; the test `words` looks for them.
- `host/`: the program's side, if any: `page.def` names the page's signals and the function for each; `*.c` and `*.cpp` have those functions and the moments of `kit/host/tile.h` (`on_start`, `on_beat`, ...).
- `app.conf`: name, ID and version, for the manifest and the program.
- `tests/run.py`: the program in the simulator and the page in the PC's Qt, with `kit/sim/ihu_app.py`.
- `site/page.json`: the texts and pictures of the landing page, which `kit/tools/ihu-site.py` makes with `app.conf` and GitHub serves on each push to `main` (`.github/workflows/pages.yml`). `make site` makes it in `build/site`. Keep it true to the README: what it does, and what has run in a car.
- `host/car.c` and the car's part of `host/sound.c` call what was only read in a 3.2's firmware: they ask `unit_car_calls()` first (the kit's `log.h`), and the tests `ihu-30`, `ihu-unknown`, `ihu-30-tried` and `ihu-30-left` must stay.
- **GPL-2.0-only**, because of the emulator. The kit's `host/` is MIT and is used here; nothing of this repository goes back into the kit, and nothing of Slint (GPL-3.0) comes in.
- `third_party/quicknes`: the emulator, unmodified (`ORIGIN.txt`). Keep it so.
- `host/play.cpp`: when a game goes on, on Qt's thread; `host/game.c`: the second thread, which reads the sticks and plays; `host/sound.c` gives the sound away and thereby sets the speed; `host/screen.c` draws the picture in OpenGL over the page; `host/car.c` asks whether the car drives.
- `make shots` makes the pictures of the README: copy `build/shots/*.png` to `images/`. The game in them is taken from `images/nes-game.png` itself, for the page only leaves its place free.
- It has no games and must never get any without a licence that allows it.
- A game goes on only when the car, or a person who was asked, says that it stands: the tests `drives`, `sets-off` and `silent*` must stay.
- It writes only to `data\\games` and `data\\saves` of its own folder, never to a stick but for its log: the tests `keep`, `copy-*`, `sequel` and `saves` must stay.
- What a game keeps (`data\\saves`, in `host/game.c`: `take_up`, `keep_battery`, `keep_place`) is named by a number made of the game's bytes, never by its name. A file there is whole or absent: `put_file` and `read_kept`.
- `kit/`: never edit it here. Change the kit in its own repository, then move the pin: `git -C kit fetch && git -C kit checkout <commit> && git add kit`.

## Build and test

```sh
git submodule update --init      # once per clone
make test                        # 48 PASS lines; ONLY="..." for some; pictures in build/test
make test KIT=../sensus-kit      # against a kit that is being changed
make run                         # by hand in the simulator
```

A pass says nothing about a car: say "simulator only" of a version until somebody reports a run in a car, with the IHU version.

## Release

`kit/skills/sensus-kit/scripts/release.py` has the steps and checks them: version in `app.conf`, `CHANGELOG.md`, tests, a tag `v<VersionName>`, the package. Ask the maintainer before a tag is pushed or a package goes to the store.
Versions up to 0.1.1-beta were made in `sensus-slint` and have their tags there (`nes-<version>`); the first one from here is the next.
