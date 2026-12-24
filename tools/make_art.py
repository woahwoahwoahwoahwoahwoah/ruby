import struct
import sys
from pathlib import Path

from PySide6.QtCore import QBuffer, QByteArray, QIODevice, Qt
from PySide6.QtGui import QImage, QPainter
from PySide6.QtSvg import QSvgRenderer

from gem import gem, small_gem

ASSETS = Path(__file__).resolve().parent.parent / "assets"

def poly(points, fill, extra=""):
    path = " ".join(f"{x:g},{y:g}" for x, y in points)
    return f'<polygon points="{path}" fill="{fill}"{extra}/>'


def svg(size, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}">{"".join(body)}</svg>\n'


PROFILES = {
    "P": [(24, 11), (28.5, 13), (30.5, 17.5), (28.5, 22), (31.5, 24.5), (27.5, 26), (29.5, 34), (34, 37), (34, 41), (24, 41)],
    "R": [(24, 11), (26.5, 11), (26.5, 14.5), (30, 14.5), (30, 11), (34.5, 11), (34.5, 18.5), (30.5, 22), (31, 33), (35.5, 37), (35.5, 41), (24, 41)],
    "B": [(24, 6), (26.4, 8.6), (25.2, 11), (30.5, 17), (31.5, 22), (28, 26.5), (31, 29), (27.5, 30.5), (29, 34.5), (34.5, 37.5), (34.5, 41), (24, 41)],
    "Q": [(24, 7), (27.4, 20), (33, 9.5), (32.6, 21.5), (39.5, 14), (34.5, 29), (31.5, 32), (33, 35.5), (36, 38), (36, 41), (24, 41)],
    "K": [(24, 4.5), (25.7, 4.5), (25.7, 7.4), (28.8, 7.4), (28.8, 10.6), (25.7, 10.6), (25.7, 15), (31, 15.5), (37, 19), (38, 24), (33, 31), (33, 35.5), (36, 38), (36, 41), (24, 41)],
}
KNIGHT = [(26.5, 7), (29.5, 11.5), (35, 17.5), (37.5, 26.5), (35.5, 36.5), (36.5, 38), (36.5, 41), (13.5, 41), (13.5, 38), (17, 34.5), (22.5, 28.5), (23.5, 24.5), (18.5, 25.5), (14.5, 29), (10.5, 26.5), (11.5, 21.5), (16.5, 14.5), (22, 11)]
KNIGHT_SHADE = [(26.5, 7), (29.5, 11.5), (35, 17.5), (37.5, 26.5), (35.5, 36.5), (36.5, 38), (36.5, 41), (26, 41), (26.5, 34), (30.5, 25), (28, 16)]
TONES = {"w": ("#F4EFEF", "#C6BDC0", "#3A3336", "#8E8387"), "b": ("#3A3337", "#191619", "#A2979B", "#6A6065")}


def piece(side, kind):
    lit, shade, edge, detail = TONES[side]
    if kind == "N":
        outline, dark = KNIGHT, KNIGHT_SHADE
    else:
        dark = PROFILES[kind]
        outline = dark + [(48 - x, y) for x, y in reversed(dark)]
    body = [poly(outline, lit), poly(dark, shade)]
    if kind == "N":
        body.append(poly([(17.5, 18.5), (20.5, 16.5), (20.5, 18.8)], edge))
    if kind == "B":
        body.append(f'<path d="M24 14.5V22M20.8 18.2H27.2" stroke="{edge}" stroke-width="1.3" fill="none"/>')
    if kind == "R":
        body.append(f'<path d="M17.5 22H30.5" stroke="{detail}" stroke-width="1" fill="none"/>')
    if kind in "QK":
        body.append(f'<path d="M15.5 31.5H32.5" stroke="{detail}" stroke-width="1" fill="none"/>')
    body.append(poly(outline, "none", f' stroke="{edge}" stroke-width="1.1" stroke-linejoin="round"'))
    return svg(48, body)


def render(markup, size):
    scale = 4 if size <= 256 else 1
    image = QImage(size * scale, size * scale, QImage.Format_ARGB32_Premultiplied)
    image.fill(Qt.transparent)
    painter = QPainter(image)
    painter.setRenderHint(QPainter.Antialiasing)
    QSvgRenderer(QByteArray(markup.encode())).render(painter)
    painter.end()
    image = image.scaled(size, size, Qt.IgnoreAspectRatio, Qt.SmoothTransformation)
    data = QByteArray()
    buffer = QBuffer(data)
    buffer.open(QIODevice.WriteOnly)
    image.save(buffer, "PNG")
    return bytes(data)


def main():
    (ASSETS / "pieces").mkdir(parents=True, exist_ok=True)
    full, small = gem(), small_gem()
    (ASSETS / "ruby.svg").write_text(full)
    (ASSETS / "ruby-small.svg").write_text(small)
    (ASSETS / "ruby-1024.png").write_bytes(render(full, 1024))
    for side in "wb":
        for kind in "KQRBNP":
            (ASSETS / "pieces" / f"{side}{kind}.svg").write_text(piece(side, kind))
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    frames = [render(small if s <= 24 else full, s) for s in sizes]
    offset = 6 + 16 * len(sizes)
    header, payload = struct.pack("<HHH", 0, 1, len(sizes)), b""
    for size, frame in zip(sizes, frames):
        header += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(frame), offset + len(payload))
        payload += frame
    (ASSETS / "ruby.ico").write_bytes(header + payload)
    if len(sys.argv) > 1:
        sheet = QImage(1000, 640, QImage.Format_RGB32)
        sheet.fill(0xFF0B0A0C)
        painter = QPainter(sheet)
        painter.setRenderHint(QPainter.Antialiasing)
        x = 20
        for size in (400, 128, 48, 32, 24, 22, 16):
            source = small if size <= 24 else full
            image = QImage.fromData(render(source, size))
            painter.drawImage(x, 20, image)
            x += size + 24
        for row, side in enumerate("wb"):
            for col, kind in enumerate("KQRBNP"):
                for shift, color in ((0, 0xFF968C8F), (480, 0xFF5B5356)):
                    left, top = 20 + col * 78 + shift, 460 + row * 80
                    painter.fillRect(left, top, 78, 78, color)
                    painter.drawImage(left + 3, top + 3, QImage.fromData(render(piece(side, kind), 72)))
        painter.end()
        sheet.save(sys.argv[1])


main()
