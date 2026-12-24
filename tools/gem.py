import math

TABLE = [(82, 20), (174, 20), (218, 39), (173, 54), (83, 54), (38, 39)]
TIP, SHOULDER, JOINT, CREST, CULET = (10, 78), (66, 106), (55, 44.67), (128, 54), (128, 242)


def mirror(point):
    return 256 - point[0], point[1]


def tone(value):
    ramp = [(0.0, (70, 4, 16)), (0.3, (128, 8, 27)), (0.55, (184, 14, 35)), (0.78, (222, 26, 45)), (1.0, (240, 48, 56))]
    value = min(1, max(0, value))
    for (low, a), (high, b) in zip(ramp, ramp[1:]):
        if value <= high:
            t = (value - low) / (high - low)
            return "#" + "".join(f"{round(x + (y - x) * t):02X}" for x, y in zip(a, b))


def inset(points, amount):
    area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1]))
    turn = 1 if area > 0 else -1
    lines = []
    for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1]):
        length = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (x1 - x0) / length, (y1 - y0) / length
        lines.append((x0 - dy * amount * turn, y0 + dx * amount * turn, dx, dy))
    result = []
    for (x0, y0, dx0, dy0), (x1, y1, dx1, dy1) in zip(lines[-1:] + lines[:-1], lines):
        t = ((x1 - x0) * dy1 - (y1 - y0) * dx1) / (dx0 * dy1 - dy0 * dx1)
        result.append((x0 + dx0 * t, y0 + dy0 * t))
    return result


def build(facets, gap):
    defs, body = [], []
    for i, (points, start, end, near, far) in enumerate(facets):
        defs.append(f'<linearGradient id="f{i}" gradientUnits="userSpaceOnUse" x1="{start[0]}" y1="{start[1]}" x2="{end[0]}" y2="{end[1]}">'
                    f'<stop offset="0" stop-color="{tone(near)}"/><stop offset="1" stop-color="{tone(far)}"/></linearGradient>')
        outline = "L".join(f"{x:.2f} {y:.2f}" for x, y in inset(points, gap / 2))
        body.append(f'<path d="M{outline}Z" fill="url(#f{i})"/>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>{"".join(defs)}</defs>{"".join(body)}</svg>\n')


def gem():
    left, right = SHOULDER, mirror(SHOULDER)
    return build([
        (TABLE, (70, 16), (190, 62), 1.00, 0.72),
        ([TABLE[5], JOINT, TIP], (46, 38), (14, 78), 0.86, 0.70),
        ([JOINT, SHOULDER, TIP], (50, 48), (40, 98), 0.70, 0.50),
        ([JOINT, TABLE[4], SHOULDER], (68, 46), (66, 106), 0.90, 0.74),
        ([TABLE[4], CREST, SHOULDER], (84, 54), (90, 100), 0.80, 0.62),
        ([CREST, right, left], (128, 54), (128, 106), 1.00, 0.78),
        ([CREST, mirror(TABLE[4]), right], (172, 54), (166, 100), 0.68, 0.50),
        ([mirror(TABLE[4]), mirror(JOINT), right], (188, 46), (190, 106), 0.76, 0.56),
        ([mirror(JOINT), mirror(TIP), right], (206, 48), (216, 98), 0.46, 0.30),
        ([TABLE[2], mirror(TIP), mirror(JOINT)], (210, 38), (242, 78), 0.62, 0.44),
        ([TIP, left, CULET], (30, 84), (118, 226), 0.74, 0.40),
        ([left, right, CULET], (92, 106), (146, 226), 0.92, 0.56),
        ([right, mirror(TIP), CULET], (226, 84), (138, 226), 0.42, 0.10),
    ], 5.5)


def small_gem():
    left, right = SHOULDER, mirror(SHOULDER)
    return build([
        ([TABLE[0], TABLE[1], TABLE[2], TABLE[3], TABLE[4], TABLE[5]], (70, 16), (190, 62), 1.00, 0.80),
        ([TABLE[5], TABLE[4], left, TIP], (46, 38), (50, 100), 0.86, 0.66),
        ([TABLE[4], TABLE[3], right, left], (100, 54), (156, 106), 0.98, 0.72),
        ([TABLE[3], TABLE[2], mirror(TIP), right], (200, 40), (216, 100), 0.62, 0.42),
        ([TIP, left, CULET], (30, 84), (118, 226), 0.76, 0.50),
        ([left, right, CULET], (92, 106), (146, 226), 0.92, 0.64),
        ([right, mirror(TIP), CULET], (226, 84), (138, 226), 0.46, 0.24),
    ], 9)
