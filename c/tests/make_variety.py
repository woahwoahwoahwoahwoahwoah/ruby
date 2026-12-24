import json
import random
import sys
from pathlib import Path

from PySide6.QtCore import QByteArray, QPointF, QRect, QRectF, Qt
from PySide6.QtGui import QColor, QFont, QFontInfo, QGuiApplication, QImage, QPainter, QPen, QRawFont
from PySide6.QtSvg import QSvgRenderer

HERE = Path(__file__).resolve().parent
SCREENSHOTS = {
    "chesscom": ("chesscom-italian-white.png", 222, 66, 768),
    "lichess": ("lichess-italian-black.png", 378, 65, 696),
    "horsey": ("lichess-italian-horsey.png", 378, 65, 696),
    "fen2image": ("fen2image-italian.png", 0, 0, 480),
    "tds": ("pale-blue-tds-board.png", 319, 135, 564),
    "reddit": ("reddit-page-board.png", 304, 252, 981),
    "book": ("book-latex-page.png", 204, 185, 333),
}
THEMES = [("#f0d9b5", "#b58863"), ("#eeeed2", "#769656"), ("#dee3e6", "#8ca2ad"), ("#e8e0f0", "#9f8fb8"),
          ("#d6d6d6", "#8c8c8c"), ("#c9b28f", "#7a5a3c"), ("#968c8f", "#5b5356"), ("#ffffff", "#5b8fc9")]
GLYPHS = dict(zip("KQRBNP", range(6)))


def expand(fen, flip):
    text = "".join("." * int(c) if c.isdigit() else c for c in fen if c != "/")
    return text[::-1] if flip else text


def random_board(rng):
    board = ["."] * 64
    squares = list(range(64))
    rng.shuffle(squares)
    pool = "K" + "k" + "".join(rng.choices("QRRBBNNPPPPPPqrrbbnnpppppp", k=rng.randint(6, 26)))
    for piece in pool:
        for square in squares:
            if board[square] == "." and not (piece in "Pp" and square // 8 in (0, 7)):
                board[square] = piece
                break
        rng.shuffle(squares)
    return board


class Screenshot:
    def __init__(self, name):
        file, x, y, size = SCREENSHOTS[name]
        manifest = json.loads((HERE / "testset-manifest.json").read_text())[file]
        truth = expand(manifest["fen"], manifest["orientation"] == "black")
        self.cell = size / 8
        image = QImage(str(HERE / "fixtures" / file)).convertToFormat(QImage.Format_RGB32)
        self.tiles = {}
        for i, piece in enumerate(truth):
            left, top = round(x + i % 8 * self.cell), round(y + i // 8 * self.cell)
            side = round(self.cell)
            self.tiles.setdefault((piece, (i + i // 8) % 2), []).append(image.copy(QRect(left, top, side, side)))

    def draw(self, painter, rng, board, cell):
        for i in range(64):
            parity = (i + i // 8) % 2
            options = self.tiles.get((board[i], parity))
            if not options:
                board[i] = "."
                options = self.tiles[(".", parity)]
            painter.drawImage(QRectF(i % 8 * cell, i // 8 * cell, cell, cell), rng.choice(options))


class Drawn:
    def __init__(self, kind, name):
        self.kind, self.name = kind, name
        self.paths = {}
        if kind == "font":
            font = QFont(name)
            font.setPixelSize(100)
            font.setStyleStrategy(QFont.NoFontMerging)
            if QFontInfo(font).family() != name:
                raise ValueError(name)
            raw = QRawFont.fromFont(font)
            for piece, offset in GLYPHS.items():
                glyph = raw.glyphIndexesForString(chr(0x265A + offset))[0]
                path = raw.pathForGlyph(glyph)
                box = path.boundingRect()
                if glyph == 0 or box.isEmpty():
                    raise ValueError(name)
                path.translate(-box.center())
                self.paths[piece] = path
            self.tall = max(p.boundingRect().height() for p in self.paths.values())
        else:
            self.renderers = {}
            for file in Path(name).glob("*.svg"):
                self.renderers[file.stem] = QSvgRenderer(QByteArray(file.read_bytes()))

    def draw(self, painter, rng, board, cell):
        light, dark = (QColor(c) for c in rng.choice(THEMES))
        white, black = rng.choice([("#ffffff", "#000000"), ("#f8f8f8", "#404040"), ("#fff4e0", "#5a3a24"), ("#ffffff", "#262626")])
        recent = rng.sample(range(64), 2) if rng.random() < 0.6 else []
        glow = QColor(rng.choice(["#ffff33", "#9bc700", "#33aaff"]))
        glow.setAlphaF(0.45)
        coordinates = rng.random() < 0.5
        for i in range(64):
            box = QRectF(i % 8 * cell, i // 8 * cell, cell, cell)
            base, other = (light, dark) if (i + i // 8) % 2 == 0 else (dark, light)
            painter.fillRect(box, base)
            if i in recent:
                painter.fillRect(box, glow)
            if coordinates and (i % 8 == 0 or i // 8 == 7):
                font = QFont("Segoe UI")
                font.setPixelSize(max(7, int(cell * 0.2)))
                painter.setFont(font)
                painter.setPen(other)
                if i % 8 == 0:
                    painter.drawText(box.adjusted(2, 0, 0, 0), Qt.AlignLeft | Qt.AlignTop, str(8 - i // 8))
                if i // 8 == 7:
                    painter.drawText(box.adjusted(0, 0, -2, 0), Qt.AlignRight | Qt.AlignBottom, "abcdefgh"[i % 8])
            piece = board[i]
            if piece == ".":
                continue
            if self.kind == "svg":
                self.renderers[("w" if piece.isupper() else "b") + piece.upper()].render(painter, box.adjusted(cell * .05, cell * .05, -cell * .05, -cell * .05))
                continue
            painter.save()
            painter.translate(box.center())
            factor = cell * 0.8 / self.tall
            painter.scale(factor, factor)
            fill, edge = (white, black) if piece.isupper() else (black, white if QColor(black).lightness() < 30 else black)
            painter.strokePath(self.paths[piece.upper()], QPen(QColor(edge if piece.isupper() else "#101010"), 6, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin))
            painter.fillPath(self.paths[piece.upper()], QColor(fill))
            painter.restore()


def annotate(painter, rng, board, cell):
    if rng.random() < 0.35:
        painter.setPen(Qt.NoPen)
        painter.setBrush(QColor(20, 85, 30, 128))
        radius = cell * rng.uniform(0.12, 0.17)
        for i in rng.sample([i for i in range(64) if board[i] == "."], 6):
            painter.drawEllipse(QPointF((i % 8 + 0.5) * cell, (i // 8 + 0.5) * cell), radius, radius)
    if rng.random() < 0.2:
        a, b = rng.sample(range(64), 2)
        painter.setPen(QPen(QColor(21, 120, 27, 150), cell * 0.16, Qt.SolidLine, Qt.RoundCap))
        painter.drawLine(QPointF((a % 8 + 0.5) * cell, (a // 8 + 0.5) * cell), QPointF((b % 8 + 0.5) * cell, (b // 8 + 0.5) * cell))


def degrade(image, rng, folder):
    choice = rng.choice(["none", "none", "none", "jpeg", "blur", "dim"])
    if choice == "jpeg":
        path = str(folder / "tmp.jpg")
        image.save(path, "JPG", rng.randint(45, 75))
        return QImage(path)
    if choice == "blur":
        f = rng.uniform(0.6, 0.8)
        small = image.scaled(int(image.width() * f), int(image.height() * f), Qt.IgnoreAspectRatio, Qt.SmoothTransformation)
        return small.scaled(image.size(), Qt.IgnoreAspectRatio, Qt.SmoothTransformation)
    if choice == "dim":
        painter = QPainter(image)
        painter.fillRect(image.rect(), QColor(0, 0, 0, rng.randint(50, 110)))
        painter.end()
    return image


def main():
    app = QGuiApplication([])
    out, seed, count, designs = Path(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4].split(",")
    out.mkdir(parents=True, exist_ok=True)
    rng = random.Random(seed)
    images = []
    for design in designs:
        if design in SCREENSHOTS:
            source = Screenshot(design)
        elif design.startswith("svg:"):
            source = Drawn("svg", design[4:])
            design = "svg-" + Path(design[4:]).name
        else:
            source = Drawn("font", design)
        for n in range(count):
            board = random_board(rng)
            cell = rng.choice([28, 34, 40, 48, 56, 64, 72, 80])
            size = cell * 8
            frame = QImage(1366, 768, QImage.Format_RGB32)
            frame.fill(QColor(rng.choice(["#161512", "#302e2b", "#ffffff", "#ececec", "#1f2937"])))
            x, y = rng.randint(10, 1366 - size - 10), rng.randint(10, 768 - size - 10)
            painter = QPainter(frame)
            painter.setRenderHints(QPainter.Antialiasing | QPainter.SmoothPixmapTransform | QPainter.TextAntialiasing)
            painter.translate(x, y)
            source.draw(painter, rng, board, cell)
            annotate(painter, rng, board, cell)
            painter.end()
            frame = degrade(frame, rng, out)
            file = f"{design.replace(' ', '')}-{n:02d}.png"
            frame.save(str(out / file))
            images.append({"file": file, "design": design.replace(" ", ""), "x": x, "y": y, "size": size, "squares": "".join(board)})
    (out / "manifest.json").write_text(json.dumps({"images": images}))
    print(len(images), "images")


main()
