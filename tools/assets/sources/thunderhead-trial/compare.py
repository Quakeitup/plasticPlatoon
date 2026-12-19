"""The shipped Thunderhead and the Sculta trial, with matched cameras."""

import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

DEST = Path(__file__).resolve().parents[4] / "build/thunderhead-trial"
stats = json.loads((DEST / "stats.json").read_text())


def font(size, mono=False):
    family = "UbuntuMono-B.ttf" if mono else "Ubuntu-B.ttf"
    return ImageFont.truetype("/usr/share/fonts/truetype/ubuntu/" + family, size)


def panel(key, name):
    if key.startswith(("fps", "ads")):
        folder = DEST / ("before" if name == "original" else "after")
        frame = Image.open(folder / "screenshots" / f"{key}.png")
        x = 310 if key.startswith("ads") else 483
        return frame.crop((x, 300, x + 660, 720))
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
    for i, (name, title) in enumerate(
        [("original", "Current Thunderhead"), ("revised", "Revised Thunderhead")]
    ):
        x = i * (w + 4)
        draw.text(
            (x + 24, 41), title, font=font(32), anchor="lm", fill="#c9f58d" if i else "#f1f3ec"
        )
        model = "current" if i == 0 else "trial"
        world = stats["models/weapons/g_thunderhead/tris.md2"][model]["triangles"]
        view = stats["models/weapons/v_thunderhead/tris.md2"][model]["triangles"]
        draw.text(
            (x + w - 24, 41),
            f"{world} WORLD   /   {view} VIEW TRI",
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
    compare([("fps-fire", "FIRING   /   GL1"), ("ads-fire", "AIMED FIRE   /   GL1")], "fire.png")
    compare(
        [("fps-return", "HIP FIRE   /   GL1"), ("ads", "AIM DOWN SIGHTS   /   GL1")], "game.png"
    )
    compare(
        [
            ("world", "WORLD MODEL"),
            ("cover", "DRUM ORIENTATION   /   FRONT THREE-QUARTER VIEW"),
            ("receiver", "VIEW MODEL   /   BOLT AND SUPPORT HAND"),
            ("drum", "VIEW MODEL   /   SLEEVE AND DRUM CLEARANCE"),
        ],
        "models.png",
    )
