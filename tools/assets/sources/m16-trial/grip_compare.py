"""Matched views of the M16 trial with the two sets of hands."""

import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parents[4] / "build/m16-trial"
DEST = OUT / "grip"
stats = json.loads((DEST / "stats.json").read_text())


def font(size, mono=False):
    family = "UbuntuMono-B.ttf" if mono else "Ubuntu-B.ttf"
    return ImageFont.truetype("/usr/share/fonts/truetype/ubuntu/" + family, size)


def panel(key, name):
    if key in ("fps", "ads"):
        folder = OUT if name == "original" else DEST
        frame = Image.open(folder / "after/screenshots" / f"{key}.png")
        x = 280 if key == "ads" else 560
        return frame.crop((x, 310, x + 720, 720))
    art = Image.open(DEST / f"{key}-{name}.png").convert("RGBA")
    paper = Image.new("RGB", art.size, "#f5f5f0")
    mask = art.getchannel("A")
    shadow = mask.filter(ImageFilter.GaussianBlur(14)).point(lambda a: round(a * 0.18))
    paper.paste("#24322a", (0, 15, art.width, art.height + 15), shadow)
    paper.paste(art, mask=mask)
    return paper


def compare(rows, filename):
    images = [[panel(key, name) for name in ("original", "revised")] for key, title in rows]
    w = images[0][0].width
    dark = "#192d26"
    board = Image.new("RGB", (2 * w + 4, 82 + sum(44 + a.height for a, b in images)), dark)
    draw = ImageDraw.Draw(board)
    for i, (name, title) in enumerate([("original", "Original hands"), ("revised", "New hands")]):
        x = i * (w + 4)
        draw.text((x + 24, 41), title, font=font(32), anchor="lm", fill="#c9f58d" if i else "#f1f3ec")
        draw.text(
            (x + w - 24, 41),
            f"{stats[name]['arms_and_hands']} TRI   /   ARMS + HANDS",
            font=font(17, True),
            anchor="rm",
            fill="#d4e3d8",
        )
        y = 82
        for (_, label), pair in zip(rows, images):
            p = pair[i]
            draw.rectangle((x, y, x + w - 1, y + 43), fill="#d2edb7" if i else "#dee4db")
            draw.text((x + 24, y + 22), label, font=font(20, True), anchor="lm", fill=dark)
            board.paste(p, (x, y + 44))
            y += 44 + p.height
    board.save(DEST / filename)


if __name__ == "__main__":
    compare([("support", "SUPPORT HAND"), ("trigger", "TRIGGER HAND")], "grips.png")
    compare([("arm", "FULL VIEW MODEL"), ("thumb", "THUMB AND CUFF")], "arms.png")
    compare([("fps", "HIP FIRE   /   GL1"), ("ads", "AIM DOWN SIGHTS   /   GL1")], "game.png")
