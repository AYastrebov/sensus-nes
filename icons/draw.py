#!/usr/bin/env python3
"""icon.svg -> the package's four pictures and the logo.

  uv run --no-project --python 3.13 --with PySide6-Essentials icons/draw.py      in the app's folder, after a change to a drawing"""
import os
from pathlib import Path
os.environ['QT_QPA_PLATFORM'] = 'offscreen'
from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QGuiApplication, QImage, QPainter
from PySide6.QtSvg import QSvgRenderer

app, here = QGuiApplication([]), Path(__file__).resolve().parent


def draw(svg, to, size, inner=None):
    im = QImage(size, size, QImage.Format_ARGB32)
    im.fill(Qt.transparent)
    at = (size - (inner or size)) / 2
    p = QPainter(im)
    QSvgRenderer(str(here / 'src' / f'{svg}.svg')).render(p, QRectF(at, at, inner or size, inner or size))
    p.end()
    im.save(str(to))


for name, inner, size in (('app_pane', 62, 84), ('icon', 62, 84), ('mini', 60, 80), ('tile', 126, 176)): draw('icon', here / f'{name}.png', size, inner)
draw('icon', here.parent / 'qml/logo.png', 84)
