"""Draws the application icon and the splash screen, and writes every image the package names.

    pip install cairosvg
    python make_icons.py

Writes Icon.svg, IconSmall.svg and Splash.svg beside this file, and the images in VectorDawn/Assets.
The random facets come from a fixed seed, so the same code draws the same picture.
"""
import math
import pathlib
import random

import cairosvg

HERE = pathlib.Path(__file__).resolve().parent
ASSETS = HERE.parents[2] / "VectorDawn" / "Assets"

LIME = "#8CFF1F"
LETTER = "#E8EEF2"
BACKGROUND = "#141D26"  # the splash fades into this, and the window around it is filled with it
# From the sun outwards.
SKY = ["#FFF0C0", "#FFD98A", "#F9BC66", "#E8935A", "#A98A95", "#5584BA", "#2F69AA", "#22548F"]


def mix(a, b, t):
    pairs = zip(bytes.fromhex(a[1:]), bytes.fromhex(b[1:]))
    return "#%02X%02X%02X" % tuple(round(x + (y - x) * t) for x, y in pairs)


def ramp(colors, t):
    at = max(0.0, min(0.9999, t)) * (len(colors) - 1)
    return mix(colors[int(at)], colors[int(at) + 1], at % 1)


def polygon(points, fill, extra=""):
    return '<polygon points="%s" fill="%s"%s/>' % (" ".join("%.2f,%.2f" % p for p in points), fill, extra)


def triangles(left, top, right, bottom, size, rng):
    """Large irregular triangles over an area: a shaken grid with every other row shifted by half."""
    columns, rows = round((right - left) / size) + 3, round((bottom - top) / size) + 3
    grid = [[(left + (i - 1 + (j % 2) * 0.5 + rng.uniform(-0.27, 0.27)) * size, top + (j - 1 + rng.uniform(-0.27, 0.27)) * size)
             for i in range(columns)] for j in range(rows)]
    for j in range(rows - 1):
        for i in range(columns - 1):
            a, b, c, d = grid[j][i], grid[j][i + 1], grid[j + 1][i], grid[j + 1][i + 1]
            yield from ((a, b, c), (b, d, c)) if j % 2 == 0 else ((a, b, d), (a, d, c))


def sky(sun, area, size, reach, seed, fade=None):
    """One tone for each facet, warm at the sun and blue away from it. fade: (half width, half height) of what shows."""
    rng = random.Random(seed)
    out = ""
    for corners in triangles(*area, size, rng):
        x, y = sum(p[0] for p in corners) / 3, sum(p[1] for p in corners) / 3
        color = ramp(SKY, math.hypot(x - sun[0], (y - sun[1]) * 1.15) / reach + rng.uniform(-0.055, 0.055))
        if fade:
            # Measured at the farthest corner, so that no facet reaches past the oval.
            far = max(math.hypot((px - sun[0]) / fade[0], (py - sun[1]) / fade[1]) for px, py in corners)
            shown = min(1.0, (1 - far) * 2.6 + rng.uniform(-0.08, 0.08))
            if far >= 1 or shown <= 0:
                continue
            color = mix(BACKGROUND, color, shown)
        out += polygon(corners, color, f' stroke="{color}" stroke-width="1"')  # the stroke closes the seams
    return out


def sun(x, y, radius):
    rim = [(x + radius * math.cos(math.pi * (2 * i + 1) / 8), y + radius * math.sin(math.pi * (2 * i + 1) / 8)) for i in range(8)]
    tones = ["#FFF3CB", "#FFE39A", "#FFEBB0", "#FFF8DE"]
    return "".join(polygon([(x, y), rim[i], rim[(i + 1) % 8]], tones[i % 4], f' stroke="{tones[i % 4]}" stroke-width=".5"') for i in range(8))


def hills(small):
    if small:
        return polygon([(0, 196), (70, 158), (128, 214), (186, 158), (256, 196), (256, 256), (0, 256)], "#7A5A4C")
    facets = [([(0, 176), (34, 150), (62, 190), (40, 256), (0, 256)], "#A9826C"), ([(34, 150), (92, 206), (62, 190)], "#D9A07C"),
              ([(62, 190), (92, 206), (40, 256)], "#8A6655"), ([(92, 206), (128, 256), (40, 256)], "#6B5047"),
              ([(256, 182), (226, 146), (196, 192), (214, 256), (256, 256)], "#7A5C50"), ([(226, 146), (196, 192), (164, 210)], "#D9A07C"),
              ([(196, 192), (164, 210), (128, 256), (214, 256)], "#96705C"), ([(164, 210), (92, 206), (128, 256)], "#5A443E")]
    return "".join(polygon(points, color, f' stroke="{color}" stroke-width=".6"') for points, color in facets)


def letter_v(small, mono=None):
    """Two leaning slabs that meet in a point, each folded along its length."""
    outer, inner, top, bottom, notch = (22, 92, 44, 226, 150) if small else (26, 84, 50, 222, 158)
    fold, fold_bottom = (outer + inner) / 2 + 6, (bottom + notch) / 2 + 8

    def mirrored(points):
        return [(256 - x, y) for x, y in points]

    if mono:
        return polygon([(outer, top), (inner, top), (128, notch), (256 - inner, top), (256 - outer, top), (128, bottom)], mono)
    outside = [(outer, top), (fold, top), (128, fold_bottom), (128, bottom)]
    inside = [(fold, top), (inner, top), (128, notch), (128, fold_bottom)]
    tones = ["#5C6A76", "#1B242C", "#1B242C", "#8794A0"] if small else ["#4A5560", "#1F2932", "#2B343E", "#758187"]
    faces = zip([outside, inside, mirrored(outside), mirrored(inside)], tones)
    return ("".join(polygon(points, tone) for points, tone in faces) +
            f'<polyline points="{inner},{top} 128,{notch} {256 - inner},{top}" fill="none" stroke="{LIME}" stroke-width="{9 if small else 5}"/>')


def icon(small):
    """The small one has fewer, larger facets and a thicker V, for 48 pixels and under."""
    edge, cut = (4 if small else 8), 40
    far = 256 - edge
    tile = [(edge + cut, edge), (far - cut, edge), (far, edge + cut), (far, far - cut), (far - cut, far), (edge + cut, far),
            (edge, far - cut), (edge, edge + cut)]
    return (f'<clipPath id="tile">{polygon(tile, "#000")}</clipPath><g clip-path="url(#tile)">' +
            sky((128, 100), (0, 0, 256, 256), 64 if small else 44, 190, 5) + hills(small) + sun(128, 98, 34 if small else 30) +
            letter_v(small) + "</g>")


# Our own lettering, so no font license comes with it: straight strokes and 45 degree cuts on a grid ten high.
# For each letter its width and the lines of its strokes, which are two wide and cut off at the top and bottom of the grid.
LETTERS = {
    "V": (8, ["-.4,-1 4,9.6 8.4,-1"]), "E": (6.6, ["6.6,1 1,1 1,9 6.6,9", "1,5 6,5"]), "C": (7, ["7,1 3,1 1,3 1,7 3,9 7,9"]),
    "T": (7.2, ["0,1 7.2,1", "3.6,1 3.6,11"]), "O": (7.6, ["3,1 4.6,1 6.6,3 6.6,7 4.6,9 3,9 1,7 1,3 3,1 4.6,1"]),
    "R": (7.4, ["1,11 1,1 4.8,1 6.3,2.5 6.3,4.3 4.8,5.8 1,5.8", "3.6,5.8 6.9,11.2"]), "D": (7.6, ["1,1 4.4,1 6.6,3.2 6.6,6.8 4.4,9 1,9 1,1 4,1"]),
    "A": (8, ["-.4,11 4,.4 8.4,11", "1.8,7 6.2,7"]), "W": (11.4, ["-.2,-1 2.9,9.4 5.7,1.6 8.5,9.4 11.6,-1"]), "N": (7.8, ["1,11 1,1.4 6.8,8.6 6.8,-1"]),
}


def wordmark(center, top, height):
    out, at, gap = "", 0.0, 2.6
    for character in "VECTOR:DAWN":
        if character == ":":
            out += "".join(f'<rect x="{at + 0.5:.2f}" y="{y}" width="2.2" height="2.2" fill="{LIME}"/>' for y in (1.7, 6.4))
            at += 3.2 + gap
            continue
        width, lines = LETTERS[character]
        out += f'<g transform="translate({at:.2f} 0)">' + "".join(
            f'<polyline points="{line}" fill="none" stroke="{LETTER}" stroke-width="2" stroke-miterlimit="8"/>' for line in lines) + "</g>"
        at += width + gap
    width, scale = at - gap, height / 10
    return (f'<clipPath id="line"><rect x="-3" width="{width + 6:.2f}" height="10"/></clipPath>'
            f'<g transform="translate({center - width * scale / 2:.2f} {top}) scale({scale})" clip-path="url(#line)">{out}</g>')


def splash():
    return (f'<rect width="1240" height="600" fill="{BACKGROUND}"/>' + sky((620, 214), (60, -40, 1180, 480), 72, 430, 9, (560, 212)) +
            '<g transform="translate(436 32) scale(1.4375)">' + sun(128, 98, 32) + letter_v(False) + "</g>" + wordmark(620, 470, 66))


def document(body, width, height):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}">{body}</svg>\n'


def main():
    large, small = document(icon(False), 256, 256), document(icon(True), 256, 256)
    scene = document(splash(), 1240, 600)
    badge = document(letter_v(True, "#FFFFFF"), 256, 256)
    for name, svg in (("Icon", large), ("IconSmall", small), ("Splash", scene)):
        (HERE / f"{name}.svg").write_text(svg, encoding="utf-8", newline="\n")

    images = [("SplashScreen.scale-200", scene, 1240, 600), ("Wide310x150Logo.scale-200", scene, 620, 300),
              ("Square150x150Logo.scale-200", large, 300, 300), ("Square44x44Logo.scale-200", large, 88, 88),
              ("StoreLogo", small, 50, 50), ("LockScreenLogo.scale-200", badge, 48, 48),
              ("Square44x44Logo.targetsize-48_altform-lightunplated", small, 48, 48)]
    images += [(f"Square44x44Logo.targetsize-{size}_altform-unplated", large if size > 48 else small, size, size) for size in (16, 24, 32, 48, 256)]
    for name, svg, width, height in images:
        cairosvg.svg2png(bytestring=svg.encode(), write_to=str(ASSETS / f"{name}.png"), output_width=width, output_height=height)


if __name__ == "__main__":
    main()
