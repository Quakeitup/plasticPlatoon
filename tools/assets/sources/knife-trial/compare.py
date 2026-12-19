"""The shipped knife and the Sculta trial, with matched cameras."""

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

DEST = Path(__file__).resolve().parents[4] / "build/knife-trial"
stats = json.loads((DEST / "stats.json").read_text())


def font(size, mono=False):
    family = "UbuntuMono-B.ttf" if mono else "Ubuntu-B.ttf"
    return ImageFont.truetype("/usr/share/fonts/truetype/ubuntu/" + family, size)


def panel(key, name, revision):
    if key.startswith("fps"):
        folder = DEST / ("before" if name == "original" else "after")
        if revision and name == "original":
            folder = DEST / "draft/after"
        frame = Image.open(folder / "screenshots" / f"{key}.png")
        return frame.crop((420, 0, 1080, 720))
    art = Image.open(DEST / f"{key}-{name}.png").convert("RGBA")
    paper = Image.new("RGB", art.size, "#f5f5f0")
    mask = art.getchannel("A")
    shadow = mask.filter(ImageFilter.GaussianBlur(14)).point(lambda a: round(a * 0.18))
    paper.paste("#24322a", (0, 15, art.width, art.height + 15), shadow)
    paper.paste(art, mask=mask)
    if revision:
        return paper.resize((660, 488), Image.Resampling.LANCZOS)
    return paper


def compare(rows, filename, revision=False):
    images = [
        [panel(key, name, revision) for name in ("original", "revised")]
        for key, title in rows
    ]
    w = images[0][0].width
    dark = "#192d26"
    board = Image.new(
        "RGB", (2 * w + 4, 82 + sum(44 + a.height for a, b in images)), dark
    )
    draw = ImageDraw.Draw(board)
    titles = ("Current knife", "K-1 Scout")
    if revision:
        titles = ("K-1   /   First draft", "K-1   /   Right hand")
        draft = json.loads((DEST / "draft/stats.json").read_text())
    for i, title in enumerate(titles):
        x = i * (w + 4)
        draw.text(
            (x + 24, 41),
            title,
            font=font(32),
            anchor="lm",
            fill="#c9f58d" if i else "#f1f3ec",
        )
        model = "current" if i == 0 and not revision else "trial"
        data = draft if revision and i == 0 else stats
        world = data["models/weapons/g_knife/tris.md2"][model]["triangles"]
        view = data["models/weapons/v_knife/tris.md2"][model]["triangles"]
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
            draw.rectangle(
                (x, y, x + w - 1, y + 43), fill="#d2edb7" if i else "#dee4db"
            )
            draw.text(
                (x + 24, y + 22), label, font=font(20, True), anchor="lm", fill=dark
            )
            board.paste(p, (x, y + 44))
            y += 44 + p.height
    board.save(DEST / filename)


if __name__ == "__main__":
    if "--revision" in sys.argv:
        compare(
            [
                ("fps", "READY   /   GL1"),
                ("revision", "GRIP   /   EXPORTED VIEW MODEL"),
            ],
            "revision.png",
            True,
        )
        compare([("fps-down", "OVERHEAD SWING   /   GL1")], "swing.png", True)
        sys.exit()
    compare(
        [("fps", "READY   /   GL1"), ("fps-down", "OVERHEAD SWING   /   GL1")],
        "game.png",
    )
    compare(
        [("world", "WORLD MODEL"), ("grip", "VIEW MODEL   /   HAND AND GUARD")],
        "models.png",
    )
