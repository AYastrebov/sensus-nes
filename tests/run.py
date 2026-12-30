#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Runs the built program in sim/ihu-tile-sim.py with a cartridge of our own, and the page in the PC's Qt 6.

  run.py package-folder/ output-folder/ [part...]

It does not show that a car accepts the app, that Qt 5.1 loads the QML, how fast a unit is, that it reports several fingers, or that its sound is heard."""
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

for k in ('QT_SCALE_FACTOR', 'QT_SCREEN_SCALE_FACTORS', 'QT_FONT_DPI'):
    os.environ.pop(k, None)                               # the desktop's own scaling
os.environ['QT_ENABLE_HIGHDPI_SCALING'] = '0'
os.environ['QT_QPA_PLATFORM'] = 'offscreen'
os.environ.setdefault('QT_QUICK_BACKEND', 'software')
pkg, out = Path(sys.argv[1]), Path(sys.argv[2])
APP = Path(__file__).resolve().parents[1]
KIT = Path(os.environ.get('KIT') or APP / 'kit')
SIM = KIT / 'sim/ihu-tile-sim.py'
sys.path[:0] = [str(SIM.parent), str(APP / 'tests')]
import ihu_logs  # noqa: E402
import ihu_loop  # noqa: E402
import ihu_trouble  # noqa: E402
from cartridge import cartridge  # noqa: E402
CORES = os.cpu_count() or 1
FAST = CORES >= 8                                       # a small computer cannot play several games at once at their speed: there it is not checked that they are not slow
VERSION = re.search(r'^VersionName\s*=\s*(\S+)', (APP / 'app.conf').read_text(), re.M)[1]
BLUE, RED, GREEN, WHITE, YELLOW, PURPLE = (0, 42, 136), (181, 50, 32), (13, 148, 0), (254, 254, 254), (189, 190, 0), (164, 24, 206)
PLAY = '--state 0.3,3 --signal 1,play,1,1 '                # the second in the list: Test Game
# name -> simulator arguments, exit code, texts in this order in the log, texts not in it, colours of its pictures
GAME = PLAY + ('--shot 2.5,{out}/blue.png --signal 3,pad,1,1 --shot 3.8,{out}/red.png --signal 4,pad,128,2 --shot 4.8,{out}/green.png --signal 5,pad,9,2 --shot 5.8,{out}/white.png '
               '--signal 6,pad,0,1 --shot 6.8,{out}/again.png --signal 7,act,1 --signal 8,act,2 --signal 9,act,4 --signal 9.5,state --state 10,3 --signal 11,act,2 --signal 12,act,3 --exit-after 13.5 ').replace('--signal 9.5,state ', '')
SEEN = ['tile text \'NES Player\'', 'games: 5', 'place 8,320', 'listens for driving: 1', 'asking for full screen', 'state 4', 'cartridge of kind 0', 'goes on', 'music output is asked for', 'sound opens on device 44', 'first picture', '[game] waits', 'music output is given back',
        'goes on', 'music output is asked for', '[game] reset', 'state 3', '[game] waits', 'asking for full screen', 'state 4', 'goes on', '[game] waits', '--exit-after']
COLOURS = {'blue': BLUE, 'red': RED, 'green': GREEN, 'white': WHITE, 'again': BLUE}
ALONE = ['[game] goes on', '[game] waits', '[sound] none;']
SCENES = {
    'a9': (GAME + '--cpu a9', 0, SEEN, [], COLOURS),
    'a15': (GAME + '--cpu a15', 0, SEEN, [], COLOURS),
    'no-hmi': ('--without iviextension.dll --signal 1,play,1,1 --signal 3.5,act,1 --exit-after 4', 0, ['IVIExtension.dll: error', 'state 4', 'goes on', 'frames in'], [], {}),
    # the car's sound: another has it, none, one that hangs, nobody to ask; and the radio takes it and gives it back. The game goes on in all of them
    'busy': (PLAY + '--car busy --signal 4,act,1 --exit-after 4.5', 0, ['goes on', "it is another's", *ALONE[1:]], ['sound opens'], {}),
    'refused': (PLAY + '--car no-leave --signal 4,act,1 --exit-after 4.5', 0, ['goes on', "it is another's", *ALONE[1:]], ['sound opens'], {}),
    'no-sound': (PLAY + '--car no-sound --signal 4,act,1 --exit-after 4.5', 0, ['48000 a second: 2', *ALONE[1:]], [], {}),
    'stuck': (PLAY + '--car stuck --signal 5,act,1 --exit-after 5.5', 0, ['takes nothing any more', *ALONE[1:]], [], {}),
    'nobody': (PLAY + '--without qtvictoriaif.dll --signal 2.5,act,5 --signal 5.5,act,1 --exit-after 6', 0, ['nobody to ask', 'sound opens on device any', '[game] waits', 'ran out'], [], {}),
    'radio': (PLAY + '--car radio --signal 7,act,1 --exit-after 7.5', 0, ['sound opens', 'to another', 'its music has stopped', 'sound opens', '[game] waits', 'ran out'], [], {}),
    # the car grants it after we gave up waiting: then the sound begins; and in a pause: then it is given back
    'late': (PLAY + '--car late --signal 6,act,1 --exit-after 6.5', 0, ["it is another's", 'sound opens', '[game] waits', 'given back'], [], {}),
    'late-pause': (PLAY + '--car late --signal 2,act,1 --exit-after 4', 0, ["it is another's", '[game] waits', 'given back'], ['sound opens'], {}),
    # driving: from the start, and in a game, which then waits until somebody goes on
    'drives': (PLAY + '--car drives --signal 3,act,2 --exit-after 4', 0, ['[car] drives'], ['goes on'], {}),
    'sets-off': (PLAY + '--car sets-off --signal 4,act,2 --signal 6.5,act,2 --exit-after 8', 0, ['goes on', '[car] drives', '[game] waits', '[car] stands', 'goes on'], [], {}),
    # the car says nothing: a person is asked each time, and without a yes nothing starts
    'silent': (PLAY + '--car silent --signal 3,act,5 --signal 5,act,1 --signal 5.5,act,2 --signal 7,act,5 --exit-after 8', 0,
               ['gets asking 1', 'gets asking 2', 'somebody says that it is parked', 'gets asking 0', 'goes on', '[game] waits', 'gets asking 2', 'somebody says', 'goes on'], [], {}),
    'silent-no': (PLAY + '--car silent --signal 3,act,6 --signal 3.5,act,5 --exit-after 5', 0, ['gets asking 2', 'gets asking 0'], ['goes on', 'somebody says'], {}),
    'silent-hidden': (PLAY + '--car silent --state 3,2 --state 3.5,4 --signal 4,act,5 --exit-after 5', 0, ['gets asking 2', '[host] hidden', 'gets asking 0'], ['goes on', 'somebody says'], {}),
    # no OpenGL: no game, no crash
    'no-screen': (PLAY + '--without libglesv2.dll --exit-after 3', 0, ['libGLESv2.dll: error', 'gets trouble 8', '--exit-after'], ['goes on', 'cartridge'], {}),
    # how a finger comes is known from the first one; a touch is the last word
    'mouse': (PLAY + '--finger 0.8,mouse --finger 1.5,mouse --exit-after 2.5', 0, ['gets mouseOnly 1'], ['as touches'], {}),
    'touch': (PLAY + '--finger 0.8,mouse --finger 1.5,touch --finger 1.6,mouse --exit-after 2.5', 0, ['gets mouseOnly 1', 'gets mouseOnly 0', '--exit-after'], ['mouseOnly 0\nsim: main.qml gets mouseOnly 1'], {}),
    'many': ('--state 0.3,3 --exit-after 4', 0, ['games: 2000, on the unit: 0, and more that have no room'], [], {}),
    # files that are no games, and one of a kind that nobody knows: the list stays
    'cut': ('--state 0.3,3 --signal 1,play,0,1 --exit-after 2', 0, ['cut short'], ['goes on'], {}),
    'other': ('--state 0.3,3 --signal 1,play,2,1 --signal 1.5,play,2,1 --signal 2,play,1,1 --exit-after 3.5', 0, ['not a game for the NES', 'main.qml gets trouble 0', 'not a game for the NES', 'main.qml gets trouble 3', 'goes on'], [], {}),
    'unknown': ('--state 0.3,3 --signal 1,play,3,1 --exit-after 2', 0, ['of a kind that is not known: 4095'], ['goes on'], {}),
    'old-list': ('--state 0.3,3 --signal 1,play,1,7 --signal 1.5,play,399,1 --exit-after 2', 0, ['an older list, 7', 'an older list, 1'], ['goes on'], {}),
    'memory': ('--fail memory --state 0.3,3 --signal 3,play,1,1 --exit-after 4.5', 0, ['no memory for bytes', '--exit-after'], ['goes on'], {}),
    'thread': ('--fail thread --state 0.3,3 --signal 1,play,1,1 --exit-after 2.5', 0, ['no thread', '[host] running'], ['goes on'], {}),
    'closed': (PLAY + '--close-at 3.5', 0, ['goes on', '[host] closed', '[game] waits', 'sound is closed', 'listens no more'], ['does not end'], {}),
    # two starts that ended in a question to the car: it is not asked again
    'asked': (PLAY + '--signal 2.5,act,5 --exit-after 4', 0, ['twice while it asked about driving', 'gets asking 2', 'twice while it asked about sound', 'sound opens on device any'], ['listens for driving'], {}),
    'asked-once': (PLAY + '--exit-after 3', 0, ['listens for driving: 1', 'sound opens on device 44'], ['twice'], {}),
    # a unit that is not of the 3.2's kind: the car is not asked, for driving or for its sound, until somebody lets the app try
    'ihu-30': ('--unit 3.0 ' + PLAY + '--signal 2.5,act,5 --exit-after 4', 0, ['[unit] IHU 3.0', 'gets unit 30', 'gets carCalls 0', 'it is not asked whether it drives', 'gets asking 2', 'goes on', 'the car is not asked for its music output', 'sound opens on device any'], ['listens for driving', 'music output is asked for'], {}),
    'ihu-unknown': ('--unit none ' + PLAY + '--signal 2.5,act,5 --exit-after 4', 0, ['[unit] not known', 'gets unit 0', 'it is not asked whether it drives', 'sound opens on device any'], ['listens for driving', 'music output is asked for'], {}),
    'ihu-30-tried': ('--unit 3.0 --state 0.3,3 --signal 0.6,act,7 --signal 1,play,1,1 --exit-after 3', 0, ['the user lets it try', 'gets carCalls 1', 'listens for driving: 1', 'sound opens on device 44'], ['it is not asked whether'], {}),
    'ihu-30-left': ('--unit 3.0 --state 0.3,3 --signal 0.6,act,7 --signal 0.8,act,8 --signal 1,play,1,1 --signal 2.5,act,5 --exit-after 4', 0, ['the user lets it try', 'the user leaves out', 'it is not asked whether it drives'], ['listens for driving'], {}),
}


def stock(root):
    d = root / 'UH10/My Games'
    d.mkdir(parents=True)
    good = cartridge()
    (d / 'Test Game.nes').write_bytes(good)
    (d / 'A cut one.nes').write_bytes(good[:9000])
    (root / 'UH10/text.NES').write_text('this is a text that somebody has renamed')
    (root / 'UH10/unknown.nes').write_bytes(cartridge(4095))
    (root / 'UH10/notes.txt').write_text('no game')
    (root / 'UH10/._Test Game.nes').write_text('the shadow a Mac leaves')
    (d / 'a/b/c').mkdir(parents=True)
    (d / 'a/b/c/zz far down.nes').write_bytes(good)
    (d / '1/2/3/4/5/6').mkdir(parents=True)
    (d / '1/2/3/4/5/6/too deep.nes').write_bytes(good)


MORE = {}                                                  # what else is on the stick


def run(name, args, after=None):
    root = out / name / 'root'
    data = root / 'HDD3/Qt/0x000000BB/data'
    data.mkdir(parents=True)
    if name not in ('sticks', 'swap'): stock(root)
    if name in MORE: MORE[name](root)
    if name == 'many':
        for i in range(2100): (root / f'UH10/game {i}.nes').touch()
    if name in ('asked', 'asked-once'):
        for w in 'driving', 'sound': (data / f'asking-{w}').write_bytes(f'{VERSION} {2 if name == "asked" else 1}'.encode('utf-16-le'))
    p = subprocess.Popen([str(SIM), str(pkg / 'nes.exe'), '--id', '0xBB', '--root', str(root), *args.format(out=out / name).split()], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if after: after(root)
    try: log = p.communicate(timeout=80)[0]
    except subprocess.TimeoutExpired: p.kill(); return '', ['it hangs'], root
    (out / name / 'log.txt').write_text(log)
    bad = [ln for ln in log.splitlines() if re.search('PROBLEM|ERROR|NOT |panick', ln)]
    for f in (root / 'HDD3/homebrew').rglob('*.log'):
        if re.search(rb'Test Game|My Games|far down|cut one|text\.|unknown\.nes', f.read_bytes()): bad.append('the log has the name of a file')
    return log + f'\nexit code {p.returncode}', bad, root


def scene(name):
    args, code, want, never, colours = SCENES[name]
    log, bad, root = run(name, args)
    if not log: return bad
    bad += [f'no exit code {code}'] * (f'\nexit code {code}' not in log) + [f'{t!r} is in the log' for t in never if t in log]
    at = 0
    for t in want:
        i = log.find(t, at)
        if i < 0: bad.append(f'no {t!r} in the log' + (', or not in its place' if t in log else ''))
        else: at = i + len(t)
    loud = [int(n) for n in re.findall(r's in all, the loudest (\d+)', log)]
    if name in ('a9', 'a15', 'radio', 'nobody') and (not loud or max(loud) < 500): bad.append(f'the tone is not heard: {loud}')
    # with and without sound the game has its own speed. The simulator's two processors share one of this computer
    for n, ms, drawn in re.findall(r'(\d+) frames in (\d+) ms, (\d+) drawn', log):
        speed = int(n) * 1000 / int(ms)
        if int(n) >= 100 and name not in ('stuck', 'radio', 'closed') and not 50 * FAST < speed < 66: bad.append(f'{speed:.0f} frames a second')
        if int(drawn) > int(n) + 1 or int(drawn) < int(n) * 0.8 * FAST: bad.append(f'{drawn} of {n} frames drawn')
    if (left := [p.name for p in (root / 'HDD3/Qt/0x000000BB/data').glob('asking-*')]) and name != 'asked': bad.append(f'{left} is left')
    return bad


def pictures(name):
    """of a part that has been played; in the first thread, where Qt wants to be"""
    from PySide6.QtGui import QImage
    bad = []
    for shot, colour in (SCENES[name][4] if name in SCENES else SHOTS.get(name, {})).items():
        im = QImage(str(out / name / f'{shot}.png'))
        # the middle, the four corners of the picture, and beside it: 748 x 572 at 10,56
        for x, y in ((384, 340), (12, 58), (755, 58), (12, 625), (755, 625)):
            got = im.pixelColor(x, y).getRgb()[:3]
            if max(abs(a - b) for a, b in zip(got, colour)) > 9: bad.append(f'{shot} at {x},{y}: {got}, not {colour}')
        for x, y in ((7, 300), (761, 300), (384, 53), (384, 631)):
            if im.pixelColor(x, y).getRgb()[:3] != (13, 15, 20): bad.append(f'{shot}: something is drawn at {x},{y}')
    return bad


def sticks():
    """a stick comes, and goes in the middle of a game, which goes on"""
    def after(root):
        time.sleep(2.5); (root / 'new').mkdir(); stock(root / 'new'); (root / 'new/UH10').rename(root / 'UH10')
        time.sleep(4); shutil.rmtree(root / 'UH10')
    log, bad, _ = run('sticks', '--state 0.3,3 --signal 5.5,play,1,2 --signal 9,act,1 --signal 9.5,act,3 --exit-after 12', after)
    got = re.findall(r'\[game\] (sticks: \w+, games: \d+|goes on|waits)', log)
    want = ['sticks: none, games: 0', 'sticks: yes, games: 5', 'goes on', 'waits', 'sticks: none, games: 0']
    return bad + [f'{got}, not {want}'] * (got != want)


def swap():
    """another stick in the same place while a game runs: its games are in the list afterwards"""
    def after(root):
        time.sleep(4); d = root / 'UH10'; shutil.rmtree(d); d.mkdir(); (d / 'Another.nes').write_bytes(cartridge())
    def first(root): stock(root); after(root)
    log, bad, _ = run('swap', '--state 0.3,3 --signal 2.5,play,1,1 --signal 6,act,3 --signal 7,play,0,2 --exit-after 9', first)
    got = re.findall(r'\[game\] (sticks: \w+, games: \d+|goes on|waits)', log)
    want = ['sticks: yes, games: 5', 'goes on', 'waits', 'sticks: yes, games: 1', 'goes on']
    return bad + [f'{got}, not {want}'] * (got != want)


def tree(d): return {str(p.relative_to(d)): p.read_bytes() for p in d.rglob('*') if p.is_file() and p.suffix != '.log'}


def copies(name, args, want, never=(), after=None, more=None):
    """a run with copies: what the log has in this order, and that the stick is as it was; gives what lies on the unit then"""
    if more: MORE[name] = more
    log, bad, root = run(name, args, after)
    at = 0
    for t in want:
        i = log.find(t, at)
        if i < 0: bad.append(f'no {t!r} in the log, or not in its place')
        else: at = i + len(t)
    bad += [f'{t!r} is in the log' for t in never if t in log]
    if (root / 'UH10').exists():
        fresh = out / name / 'fresh'
        stock(fresh)
        if more: more(fresh)
        if tree(root / 'UH10') != tree(fresh / 'UH10'): bad.append('something on the stick has changed')
    return bad, tree(root / 'HDD3/Qt/0x000000BB/data/games')


def keep():
    """one is copied, the stick goes, it is played, and removed"""
    def after(root): time.sleep(4); shutil.rmtree(root / 'UH10')
    bad, there = copies('keep', '--state 0.3,3 --signal 1.5,copy,1,1 --signal 6.5,play,0,3 --signal 8.5,act,1 --signal 9,act,3 --signal 10,remove,0,4 --exit-after 11.5',
                        ['games: 5, on the unit: 0', '[copy] one: 0', 'games: 5, on the unit: 1', 'sticks: none, games: 1, on the unit: 1', 'goes on', '[game] waits', '[copy] removed: 0', 'games: 0, on the unit: 0'], after=after)
    return bad + [f'{list(there)} is left'] * bool(there)


def copy_all():
    """all; a file that is no game is left out, a second game of the same name gets a number; one on a stick is not removed"""
    def more(root): (root / 'UH10/Other').mkdir(); (root / 'UH10/Other/test game.nes').write_bytes(cartridge() + b'x')
    bad, there = copies('copy-all', '--state 0.3,3 --signal 1.5,copy,-1,1 --signal 5,remove,5,2 --exit-after 7',
                        ['games: 6, on the unit: 0', '[copy] 6 of 6, 1 of them left out', 'gets trouble 11', 'games: 6, on the unit: 5', '[copy] removed'], more=more)
    good = cartridge()
    if sorted(there.values()) != sorted([good, good, good[:9000], good + b'x', cartridge(4095)]): bad.append(f'on the unit: { {k: len(v) for k, v in there.items()} }')
    if 'unknown.nes' not in there or sorted(k.lower() for k in there if k.lower().startswith('test game')) != ['test game 2.nes', 'test game.nes']: bad.append(f'names: {sorted(there)}')
    return bad


def sequel():
    """Games of one kind of cartridge are of one size. The unit's "Ninja 2" does not hide the stick's "Ninja", and a third "ninja" of that size gets a name of its own"""
    good = cartridge()
    a, b, c = (good[:-1] + bytes([i]) for i in (1, 2, 3))
    def more(root):
        (root / 'UH10/Other').mkdir()
        (root / 'UH10/Ninja.nes').write_bytes(a); (root / 'UH10/Ninja 2.nes').write_bytes(b); (root / 'UH10/Other/ninja.nes').write_bytes(c)
        if root.name == 'root': (root / 'HDD3/Qt/0x000000BB/data/games').mkdir(); (root / 'HDD3/Qt/0x000000BB/data/games/Ninja 2.nes').write_bytes(b)
    bad, there = copies('sequel', '--state 0.3,3 --signal 1.5,copy,-1,1 --exit-after 5', ['games: 8, on the unit: 1', '[copy] 7 of 7, 1 of them left out', 'games: 8, on the unit: 7'], more=more)
    ninjas = {k.lower(): v for k, v in there.items() if k.lower().startswith('ninja')}
    if sorted(ninjas) != ['ninja 2.nes', 'ninja 3.nes', 'ninja.nes'] or ninjas.get('ninja 2.nes') != b or sorted(ninjas.values()) != [a, b, c]: bad.append(f'on the unit: {sorted(there)}')
    return bad


def copy_stop():
    """somebody has had enough"""
    def more(root):
        for i in range(400): (root / f'UH10/n{i}.nes').write_bytes(cartridge())
    bad, there = copies('copy-stop', '--state 0.3,3 --signal 2,copy,-1,1 --signal 2.1,act,3 --signal 5,play,1,2 --exit-after 6.5', ['on the unit: 0', '[copy] ', 'on the unit: ', 'goes on'], more=more)
    return bad + [f'{len(there)} were copied'] * (not 0 < len(there) < 300)


def copy_full():
    bad, there = copies('copy-full', '--free 400 --state 0.3,3 --signal 1.5,copy,1,1 --exit-after 3', ['no room: 400 MB', 'gets trouble 9'])
    return bad + ['something is there'] * bool(there)


def copy_refused():
    """the disk does not take the name: nothing half-done stays"""
    bad, there = copies('copy-refused', '--fail move --state 0.3,3 --signal 1.5,copy,-1,1 --signal 3,play,1,2 --exit-after 5', ['[copy] cannot be written', 'gets trouble 10', 'goes on'])
    return bad + [f'{list(there)} is there'] * bool(there)


def ends():
    """asking for the sound ends the app: twice, and from then on it plays without the car's sound"""
    bad = []
    def again(n, args):
        root = out / 'ends/root'
        p = subprocess.run([str(SIM), str(pkg / 'nes.exe'), '--id', '0xBB', '--root', str(root), *args.split()], capture_output=True, text=True, timeout=60)
        (out / f'ends/log{n}.txt').write_text(p.stdout + p.stderr)
        return p.stdout
    stock(out / 'ends/root')
    for n in 1, 2:
        if 'ends the app' not in again(n, PLAY + '--car ends-sound --exit-after 3'): bad.append(f'start {n} does not end in the question')
    log = again(3, PLAY + '--car ends-sound --exit-after 3')
    if 'ends the app' in log or 'twice while it asked about sound' not in log or 'goes on' not in log: bad.append('it is asked a third time, or does not play')
    return bad


SHOTS = {'saves': {'1-select': YELLOW, '1-start': PURPLE, '2-place': PURPLE, '3-battery': YELLOW, '4-battery': YELLOW, '5-other': BLUE, '6-none': BLUE}}


def saves():
    """What a game keeps, over starts of the app on one unit: its place, and what the battery of its cartridge kept. Select is in the battery's memory (yellow), Start only in the
    console's (purple). The files have no names of games, and nothing of it goes to the stick"""
    bad, root = [], out / 'saves/root'
    kept = root / 'HDD3/Qt/0x000000BB/data/saves'
    stock(root)
    with_battery, another = cartridge(2, battery=True), cartridge(2, battery=True)[:-1] + b'\1'
    (root / 'UH10/My Games/Test Game.nes').write_bytes(with_battery)                # the second in the list, as before
    (root / 'UH10/My Games/Zeta.nes').write_bytes(another)                         # the fifth: another game with a battery
    before = tree(root / 'UH10')
    def again(n, args, want, never=()):
        p = subprocess.run([str(SIM), str(pkg / 'nes.exe'), '--id', '0xBB', '--root', str(root), *(PLAY + args).format(out=out / 'saves').split()], capture_output=True, text=True, timeout=80)
        log = p.stdout + p.stderr
        (out / f'saves/log{n}.txt').write_text(log)
        bad.extend(f'start {n}: {ln}' for ln in log.splitlines() if re.search('PROBLEM|ERROR|NOT |panick', ln))
        at = 0
        for t in want:
            i = log.find(t, at)
            if i < 0: bad.append(f'start {n}: no {t!r} in the log, or not in its place')
            else: at = i + len(t)
        bad.extend(f'start {n}: {t!r} is in the log' for t in never if t in log)
        return sorted(f.name for f in kept.glob('*'))
    def files(n, got, *ends):
        if [f.rsplit('.', 1)[1] for f in got] != list(ends) or any(not re.fullmatch(r'[0-9a-f]{8}-[0-9a-f]+\.(battery|place)', f) for f in got): bad.append(f'start {n}: kept are {got}, not {ends}')
    def one(kind): return next(kept.glob('*.' + kind))
    # 1: both are set, and the app is closed in good order
    got = again(1, '--signal 3,pad,4,1 --signal 3.4,pad,0,0 --shot 4.4,{out}/1-select.png --signal 5,pad,8,1 --signal 5.4,pad,0,0 --shot 6.4,{out}/1-start.png --close-at 7.5',
                ['battery: 1', "the battery's memory is back: 0", 'goes on', '[game] waits', '[keep] battery, 8192 bytes: 0', '[keep] place, '], ['goes on where'])
    files(1, got, 'battery', 'place')
    if got and one('battery').read_bytes()[:1] != b'\xa5': bad.append('the battery has not what the game wrote')
    # 2: it goes on where it was, without a button; ended as a crash would, in a pause
    files(2, again(2, '--shot 3,{out}/2-place.png --signal 3.5,act,1 --exit-after 4.5', ["the battery's memory is back: 1", 'goes on where it was left: 1', 'goes on', '[keep] place, '], ['[keep] battery']), 'battery', 'place')
    # 3: a place that cannot be read: the game begins anew, with its battery; the pause puts a good place there
    one('place').write_bytes(b'not a place ' * 90)
    files(3, again(3, '--shot 3,{out}/3-battery.png --signal 3.5,act,1 --exit-after 4.5', ["the battery's memory is back: 1", 'goes on where it was left: 0', 'goes on', '[keep] place, 12'], ['[keep] battery']), 'battery', 'place')
    # 4: the unit goes out in the middle of a game: the battery was kept ten seconds after the game wrote to it. Of a file that was being written, the whole one is taken
    shutil.rmtree(kept)
    files(4, again(4, '--signal 3,pad,4,1 --signal 3.4,pad,0,0 --exit-after 15', ['goes on', '[keep] battery, 8192 bytes: 0'], ['[keep] place', '[game] waits']), 'battery')
    one('battery').rename(str(one('battery')) + '.new')
    again('4b', '--shot 3,{out}/4-battery.png --exit-after 4', ["the battery's memory is back: 1", 'goes on'], ['goes on where'])
    # 5: another game with a battery gets nothing of the first one's, and files of its own
    got = again(5, '--signal 3,act,1 --signal 3.3,act,3 --signal 4,play,4,2 --shot 6,{out}/5-other.png --signal 6.5,act,1 --exit-after 7.5',
                ["the battery's memory is back: 1", '[game] waits', "the battery's memory is back: 0", 'goes on', '[keep] place, '], ['goes on where it was left: 1'])
    if len({f.split('.')[0] for f in got}) != 2: bad.append(f'start 5: two games, but kept are {got}')
    # 6: a cartridge without a battery keeps its place only; with no room on the disk nothing is kept, and the game is played
    shutil.rmtree(kept)
    (root / 'UH10/My Games/Test Game.nes').write_bytes(cartridge())
    files(6, again(6, '--signal 3,pad,4,1 --signal 3.4,pad,0,0 --signal 4,act,1 --exit-after 5', ['battery: 0', 'goes on', '[keep] place, '], ['[keep] battery', "battery's memory"]), 'place')
    shutil.rmtree(kept)
    files(7, again(7, '--free 400 --shot 3,{out}/6-none.png --signal 3.5,act,1 --exit-after 4.5', ['goes on', '[keep] no room: 400 MB', '[keep] place, ']))
    (root / 'UH10/My Games/Test Game.nes').write_bytes(with_battery)
    if tree(root / 'UH10') != before: bad.append('something on the stick has changed')
    for f in (root / 'HDD3/homebrew').rglob('*.log'):
        if re.search(rb'Test Game|My Games|Zeta', f.read_bytes()): bad.append('the log has the name of a file')
    return bad


def words():
    """The unit's Qt 5.1 does not load a page that has one of JavaScript's old reserved words as a name; the PC's Qt does"""
    old = 'abstract boolean byte char class double enum export extends final float goto implements int interface long native package private protected public short static super synchronized throws transient volatile'
    bad = []
    for f in sorted((APP / 'qml').glob('*.qml')):
        text = re.sub(r'"(?:[^"\\\n]|\\.)*"|//[^\n]*|/\*.*?\*/', lambda m: '\n' * m[0].count('\n'), f.read_text(), flags=re.S)
        text = re.sub(r'\bproperty\s+(double|int)\b|\bsignal\s+\w+\([^)]*\)|(?<=\.)\w+', '', text)      # types, and what comes after a dot
        bad += [f'{f.name}:{text[:m.start()].count(chr(10)) + 1}: {m[0]}' for m in re.finditer(rf'\b({"|".join(old.split())})\b', text)]
    return bad


def page():
    from PySide6.QtCore import QObject, QPoint, Qt, QUrl, qInstallMessageHandler
    from PySide6.QtGui import QColor, QGuiApplication
    from PySide6.QtQuick import QQuickView
    from PySide6.QtTest import QTest
    said, bad, sent = [], [], []
    app = QGuiApplication([])
    qInstallMessageHandler(lambda kind, _, text: said.append(text))
    view = QQuickView()
    view.setResizeMode(QQuickView.SizeRootObjectToView)
    view.resize(768, 1024)
    view.setColor(QColor('#4060a0'))                      # what is behind the window
    view.setSource(QUrl.fromLocalFile(str((pkg / 'qml/main.qml').resolve())))
    item = view.rootObject()
    if not item: return ['main.qml does not load', *(e.toString() for e in view.errors())]
    item.pad.connect(lambda b, n: sent.append(('pad', b, n)))
    item.play.connect(lambda n, l: sent.append(('play', n, l)))
    item.copy.connect(lambda n, l: sent.append(('copy', n, l)))
    item.remove.connect(lambda n, l: sent.append(('remove', n, l)))
    item.act.connect(lambda n: sent.append(('act', n)))
    item.wantsFullScreen.connect(lambda: sent.append(('full',)))
    finger = QTest.createTouchDevice()

    def turn():
        for _ in range(4): app.processEvents(); time.sleep(0.004)
    def put(**v):
        for k, x in v.items(): item.setProperty(k, x)
        turn()
    def layout(x, y, w, h, full): put(placeX=x, placeY=y, placeWidth=w, placeHeight=h, full=full, banner=0 if full else 179)
    def find(n): return item.findChild(QObject, n)
    def seen(n):
        b = find(n)
        while b:
            if not b.isVisible(): return False
            b = b.parentItem()
        return True
    def middle(n, dx=0, dy=0): b = find(n); c = b.mapToScene(b.boundingRect().center()); return QPoint(int(c.x() + dx), int(c.y() + dy))
    def expect(what, got, want):
        if got != want: bad.append(f'{what}: {got!r}, not {want!r}')
    def told(): turn(); s = sent[:]; sent.clear(); return s
    def tap(n):
        if not seen(n): bad.append(f'{n} is not on the screen'); return
        QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, middle(n))
    def shot(n): turn(); im = view.grabWindow(); im.save(str(out / f'{n}.png')); return im

    layout(8, 499, 748, 397, 0); view.show(); turn()
    expect('before the first list', find('empty').property('text'), 'Reading...')
    put(games='1'); expect('no games', find('empty').property('text')[:15], 'No games found.'); shot('tile-empty')
    names = ['<b>Bold & co', 'Überspiel Ы', 'A name of a game that goes on and on and on until the line is at its end and then some'] + [f'Game {i}' for i in range(40)]
    put(games='\n'.join(['2'] + [f'{n}\tNES/Games\t0' if i % 2 else f'{n}\t\t{int(i == 0)}' for i, n in enumerate(names)]))
    shot('tile-list'); expect('all are shown', find('under').property('text'), 'Play only while parked')
    put(games=item.property('games').replace('2', '2\t1        ', 1)); expect('not all are shown', find('under').property('text'), f'Only {len(names)} are shown, there are more'); expect('the number', item.property('listNumber'), 2)
    tap('fullScreen'); expect('full screen', told(), [('full',)])
    layout(10, 56, 748, 856, 1)
    im = shot('full-list')
    for x, y in ((5, 500), (762, 500), (300, 40), (300, 920)): expect(f'outside at {x},{y}', im.pixelColor(x, y).name(), '#4060a0')
    r = find('rows').mapToScene(find('rows').boundingRect().topLeft())
    row = lambda i: QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(300, int(r.y()) + 80 * i + 40))
    row(1); expect('the second game', told(), [('play', 1, 2)])
    put(phase=1); shot('full-reading'); row(2); expect('one at a time', told(), [])
    put(phase=0, trouble=4); expect('trouble', find('note').property('text'), 'This kind of cartridge is not supported'); shot('full-trouble')
    row(0); put(trouble=0); expect('trouble was read', find('note').property('text'), ''); told()
    put(driving=1); row(0); expect('not while driving', told(), []); shot('full-driving'); put(driving=0)
    # another unit than a 3.2: the page says what is left out, and has the button to try it
    expect('nothing of it on a 3.2', seen('otherUnit'), False)
    put(unit=30, carCalls=0); expect('an IHU 3.0', seen('otherUnit'), True); shot('full-ihu30')
    tap('tryCar'); expect('try them', told(), [('act', 7)]); put(carCalls=1); tap('tryCar'); expect('leave them out', told(), [('act', 8)])
    put(unit=32, carCalls=1)

    # copies
    def button(i): return QTest.mouseClick(view, Qt.LeftButton, Qt.NoModifier, QPoint(660, int(r.y()) + 80 * i + 40))
    expect('how many to copy', find('copyAll').property('label'), f'Copy all ({len(names) - 1})')
    button(1); expect('copy one', told(), [('copy', 1, 2)])
    tap('copyAll'); expect('copy all', told(), [('copy', -1, 2)])
    button(0); expect('removing is asked first', told(), []); shot('full-sure'); button(0); expect('and then done', told(), [('remove', 0, 2)])
    put(phase=3, copied=2, toCopy=42); expect('how far', find('note').property('text'), 'Copying 3 of 42'); expect('stop is there', seen('copyAll'), False); shot('full-copying')
    button(1); row(1); expect('nothing else meanwhile', told(), []); tap('stop'); expect('stop', told(), [('act', 3)])
    put(phase=0, trouble=9); expect('no room', find('note').property('text'), "The unit's disk has no room left"); put(trouble=0)
    put(driving=1); button(1); tap('copyAll'); expect('no copies while driving', told(), []); put(driving=0)

    # is it parked?
    put(asking=1); expect('no buttons yet', seen('parked'), False); row(0); expect('nothing behind it', told(), []); put(asking=2); shot('question'); row(0); expect('nothing behind it', told(), [])
    tap('parked'); tap('notParked'); expect('the answers', told(), [('act', 5), ('act', 6)])
    put(phase=2, paused=1); shot('question-game'); tap('parked'); expect('in a game', told(), [('act', 5)]); put(phase=0, paused=0, asking=0); expect('no question', seen('question'), False)

    # the pad, with several fingers
    put(phase=2, sound=1); im = shot('pad')
    expect('nothing covers the picture', {im.pixelColor(x, y).name() for x in range(12, 756, 20) for y in range(58, 626, 20)}, {'#000000'})
    told()
    def touch(*what):
        s = QTest.touchEvent(view, finger)
        for kind, i, p in what: getattr(s, kind)(i, p, view)
        s.commit(); return told()
    right, up_left = middle('cross', 90), middle('cross', -60, -60)
    expect('right', touch(('press', 0, right)), [('pad', 128, 1)])
    expect('and A', touch(('move', 0, right), ('press', 1, middle('a'))), [('pad', 129, 2)]); shot('pad-held')
    ab = (middle('a') + middle('b')) / 2
    expect('A and B with one thumb', touch(('move', 0, right), ('move', 1, ab)), [('pad', 131, 2)])
    expect('the thumb goes on to B', touch(('move', 0, right), ('move', 1, middle('b'))), [('pad', 130, 2)])
    expect('up and left', touch(('move', 0, up_left), ('move', 1, middle('b'))), [('pad', 82, 2)])
    far = QPoint(400, 990)
    expect('the cross keeps its thumb', touch(('move', 0, far), ('move', 1, middle('b')))[-1:], [('pad', 162, 2)])
    expect('one is lifted', touch(('release', 0, far), ('move', 1, middle('b'))), [('pad', 2, 1)])
    expect('all are lifted', touch(('release', 1, middle('b'))), [('pad', 0, 0)])
    expect('select', touch(('press', 0, middle('select'))), [('pad', 4, 1)]); touch(('release', 0, middle('select')))
    expect('start', touch(('press', 0, middle('start'))), [('pad', 8, 1)]); touch(('release', 0, middle('start')))
    for n, bit in ('select', 4), ('start', 8):
        for dx in -44, 44: expect(f'{n}, {dx} from its middle', touch(('press', 0, middle(n, dx))), [('pad', bit, 1)]); touch(('release', 0, middle(n, dx)))
    expect('the picture is no button', touch(('press', 0, QPoint(300, 300))), []); touch(('release', 0, QPoint(300, 300)))
    # pause with a second finger, while the first holds right: nothing stays held
    touch(('press', 0, right)); expect('pause', [s for s in touch(('move', 0, right), ('press', 1, middle('pause'))) if s[0] == 'act'], [('act', 1)])
    put(paused=1); told(); expect('nothing is held', item.property('held'), 0); shot('paused'); expect('it says that the place is kept', seen('kept'), True)
    touch(('release', 0, right), ('release', 1, middle('pause'))); told()
    for n, what in ('leave', 3), ('reset', 4), ('goOn', 2): tap(n); expect(n, told(), [('act', what)])
    put(driving=1); shot('paused-driving'); tap('goOn'); expect('not while driving', told(), []); expect('it says why', find('why').property('text'), 'You can go on when the car is parked'); put(driving=0)

    # a unit that reports its one finger as a mouse
    put(paused=0); told(); expect('touches: one area', [find(n).property('enabled') for n in ('touchArea', 'mouseArea')], [True, False])
    put(mouseOnly=1); expect('mouse: one area', [find(n).property('enabled') for n in ('touchArea', 'mouseArea')], [False, True])
    QTest.mousePress(view, Qt.LeftButton, Qt.NoModifier, middle('a')); expect('mouse: A', [s[:2] for s in told()], [('pad', 1)])
    QTest.mouseMove(view, middle('b')); expect('mouse: B', [s[:2] for s in told()], [('pad', 2)])
    QTest.mouseRelease(view, Qt.LeftButton, Qt.NoModifier, middle('b')); expect('mouse: lifted', [s[:2] for s in told()], [('pad', 0)])
    tap('pause'); expect('mouse: pause', [s for s in told() if s[0] == 'act'], [('act', 1)])

    layout(8, 499, 748, 397, 0); shot('tile-waits')
    tap('tileGoOn'); tap('tileLeave'); expect('in the tile', told(), [('act', 2), ('act', 3)])
    return bad + [t for t in said if 'Injection of parameters' not in t]          # Qt 5.1 knows no other way


PARTS = {**{n: lambda n=n: scene(n) for n in SCENES}, 'sticks': sticks, 'swap': swap, 'ends': ends, 'keep': keep, 'copy-all': copy_all, 'sequel': sequel, 'copy-stop': copy_stop, 'copy-full': copy_full, 'copy-refused': copy_refused, 'saves': saves, 'words': words, 'loop': lambda: ihu_loop.check(pkg, out / 'loop'),
         'trouble': lambda: ihu_trouble.check(pkg, out / 'trouble'), 'logs': lambda: ihu_logs.check(pkg, out / 'logs'), 'page': page}
names = sys.argv[3:] or list(PARTS)
shutil.rmtree(out, ignore_errors=True)
out.mkdir(parents=True)
with ThreadPoolExecutor(max(2, min(12, CORES * 2 // 3))) as pool:                        # the page last and here: Qt wants the first thread
    waiting = {n: pool.submit(PARTS[n]) for n in names if n != 'page'}
    results = {n: page() for n in names if n == 'page'}
    results = {n: results[n] if n == 'page' else waiting[n].result() + pictures(n) for n in names}
for name, bad in results.items():
    print('PASS' if not bad else 'FAIL', name, *bad, sep='  ')
sys.stdout.flush()
os._exit(int(any(results.values())))
