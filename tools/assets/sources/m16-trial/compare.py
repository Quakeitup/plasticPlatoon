"""Lay out matched studio renders or unadjusted GL1 crops, current on the left."""

from pathlib import Path
import json
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parents[4] / "build/m16-trial"
FONT = Path("/usr/share/fonts/truetype/ubuntu")
stats = json.loads((OUT / "stats.json").read_text())
dark = "#1b2d29"
light = "#eef1e9"
accent = "#cafa80"


def label(board, xy, title, size, color, mono=False, anchor="lm"):
    font = "UbuntuMono-B.ttf" if mono else "Ubuntu-B.ttf"
    ImageDraw.Draw(board).text(
        xy, title, fill=color, font=ImageFont.truetype(FONT / font, size), anchor=anchor
    )


def sheet(title, rows, width, dest):
    factor = width / 640
    header, bar = round(76 * factor), round(43 * factor)
    board = Image.new("RGB", (2 * width + 4, header + sum(bar + h for _, h, _, _ in rows)), dark)
    for i, name in enumerate(("Current", "Sculta trial")):
        x = i * (width + 4)
        label(
            board,
            (x + round(24 * factor), header // 2),
            name,
            round(31 * factor),
            light if not i else accent,
        )
        label(
            board,
            (x + width - round(24 * factor), header // 2),
            title,
            round(16 * factor),
            "#b7c7c1",
            True,
            "rm",
        )
    y = header
    for caption, h, key, source in rows:
        for i, variant in enumerate(("current", "trial")):
            x = i * (width + 4)
            img = source(i)
            info = stats[f"models/weapons/{key}_machn/tris.md2"][variant]
            color = "#dde3db" if not i else "#d4edb8"
            board.paste(color, (x, y, x + width, y + bar))
            label(board, (x + round(24 * factor), y + bar // 2), caption, round(18 * factor), dark, True)
            label(
                board,
                (x + width - round(24 * factor), y + bar // 2),
                str(info["triangles"]) + " TRI",
                round(18 * factor),
                dark,
                True,
                "rm",
            )
            assert img.size == (width, h)
            board.paste(img, (x, y + bar))
        y += bar + h
    board.save(OUT / dest)


def plate(key):
    def render(i):
        name = ("current", "new")[i]
        art = Image.open(OUT / f"plate-{name}-{key}.png").convert("RGBA")
        mask = art.getchannel("A")
        paper = Image.new("RGB", art.size, "#f4f4ef")
        shadow = mask.filter(ImageFilter.GaussianBlur(14)).point(lambda a: round(a * 0.24))
        paper.paste("#26352b", (0, 17, art.width, art.height + 17), shadow)
        paper.paste(art, (0, 0), mask)
        return paper

    return render


def crop(name, box):
    def render(i):
        base = ("before", "after")[i]
        return Image.open(OUT / base / "screenshots" / f"{name}.png").convert("RGB").crop(box)

    return render


if "studio" in sys.argv:
    sheet(
        "M16   /   STUDIO",
        [
            ("WORLD MODEL", 434, "g", plate("profile")),
            ("VIEW MODEL WITH HANDS", 639, "v", plate("hands")),
        ],
        1148,
        "models.png",
    )

if "game" in sys.argv:
    sheet(
        "M16   /   GL1",
        [
            ("HIP FIRE", 410, "v", crop("fps", (640, 310, 1280, 720))),
            ("AIM DOWN SIGHTS", 410, "v", crop("ads", (320, 310, 960, 720))),
        ],
        640,
        "first-person.png",
    )
    sheet(
        "M16   /   GL1", [("PLAYER HELD", 460, "g", crop("held", (350, 180, 990, 640)))], 640, "held.png"
    )
