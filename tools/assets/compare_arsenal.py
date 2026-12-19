"""Build matched studio and GL1 sheets with counts from the two release archives."""

import argparse
import base64
import io
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile

from PIL import Image, ImageDraw, ImageFilter, ImageFont
from md2_assets import MD2

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/arsenal"
ITEMS = {
    "chain": "M60 heavy machine gun",
    "rail": "Sniper rifle",
    "launch": "G-8 grenade launcher",
    "rocket": "R-4 rocket launcher",
    "hyperb": "M1 flamethrower",
    "bfg": "M-8 mortar",
}
TAGS = ("before", "after")
VIEWS = {
    "world": "WORLD PICKUPS",
    "grips": "VIEW MODELS",
    "game": "HIP FIRE  /  GL1",
    "sights": "AIMING  /  GL1",
}
SHADE = "#172d26"
PAPER = "#f6f6f0"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stats():
    counts = {}
    for tag in TAGS:
        with ZipFile(OUT / f"{tag}.pk3") as archive:
            counts[tag] = {}
            for item in ITEMS:
                counts[tag][item] = {}
                for role in ("g", "v"):
                    path = f"models/weapons/{role}_{item}/tris.md2"
                    raw = archive.read(path)
                    folder = OUT / "before" if tag == "before" else ROOT
                    if raw != (folder / "baseq2" / path).read_bytes():
                        raise ValueError(f"Stale studio mesh {tag} {item}")
                    model = MD2.read(raw)
                    for skin in model.skins:
                        if archive.read(skin) != (folder / "baseq2" / skin).read_bytes():
                            raise ValueError(f"Stale studio texture {tag} {item}")
                    data = model.stats()
                    counts[tag][item][role] = {
                        k: data[k] for k in ("triangles", "render_vertices", "frames")
                    }
    (OUT / "stats.json").write_text(json.dumps(counts, indent=2) + "\n")
    return counts


def check_captures():
    for tag in TAGS:
        package = digest(OUT / f"{tag}.pk3")
        for item in ITEMS:
            folder = OUT / f"{tag}-{item}"
            report = json.loads((folder / "manifest.json").read_text())
            if (
                not report.get("complete")
                or report["package_sha256"] != package
                or report["renderer"] != "gl1"
                or report["map"] != "pp_m16_review"
            ):
                raise ValueError(f"Stale or incomplete capture in {folder}")
            for view in report["views"]:
                path = folder / "screenshots" / view["screenshot"]
                if digest(path) != view["sha256"]:
                    raise ValueError(f"Screenshot changed since capture: {path}")


def font(size, mono=False):
    return ImageFont.truetype(
        "/usr/share/fonts/truetype/ubuntu/" + ("UbuntuMono-B.ttf" if mono else "Ubuntu-B.ttf"), size
    )


def panel(tag, item, view):
    if view in ("game", "sights"):
        key = "ads" if view == "sights" else "fps-return"
        shot = Image.open(OUT / f"{tag}-{item}" / "screenshots" / f"{key}.png")
        x = 272 if view == "sights" else 427
        y = 114 if view == "sights" and item == "rail" else 212 if item in ("rail", "bfg") else 292
        return shot.crop((x, y, x + 736, 720))
    suffix = "-grip" if view == "grips" else ""
    art = Image.open(OUT / f"{tag}-{item}{suffix}.png").convert("RGBA")
    mask = art.getchannel("A")
    left, top, right, bottom = mask.getbbox()
    if min(left, top, art.width - right, art.height - bottom) < 3:
        raise ValueError(f"Model outside frame: {tag} {item} {view}")
    paper = Image.new("RGB", art.size, PAPER)
    shadow = mask.filter(ImageFilter.GaussianBlur(12)).point(lambda a: round(a * 0.19))
    paper.paste("#22352c", (0, 12, art.width, art.height + 12), shadow)
    paper.paste(art, mask=mask)
    return paper


def sheet(view, counts):
    images = {item: [panel(tag, item, view) for tag in TAGS] for item in ITEMS}
    width = images["chain"][0].width
    board = Image.new(
        "RGB", (width * 2 + 4, 82 + sum(54 + row[0].height for row in images.values())), SHADE
    )
    draw = ImageDraw.Draw(board)
    for i, tag in enumerate(TAGS):
        x = i * (width + 4)
        draw.text(
            (x + 24, 40),
            "Redesign" if i else "Original",
            font=font(34),
            fill="#c9f58d" if i else PAPER,
            anchor="lm",
        )
        draw.text(
            (x + width - 24, 40), VIEWS[view], font=font(20, True), anchor="rm", fill="#d4e3d8"
        )
        y = 82
        for number, (item, title) in enumerate(ITEMS.items(), 1):
            art = images[item][i]
            draw.rectangle((x, y, x + width - 1, y + 53), fill="#d2edb7" if i else "#dfe5dc")
            draw.text(
                (x + 24, y + 27), f"{number:02}", anchor="lm", fill="#52684e", font=font(23, True)
            )
            draw.text((x + 70, y + 26), title, font=font(26), fill=SHADE, anchor="lm")
            count = counts[tag][item]["g" if view == "world" else "v"]
            draw.text(
                (x + width - 24, y + 27),
                f"{count['triangles']} TRI",
                font=font(21, True),
                fill=SHADE,
                anchor="rm",
            )
            board.paste(art, (x, y + 54))
            y += art.height + 54
    board.save(OUT / f"{view}.png")
    print(OUT / f"{view}.png", flush=True)


def gallery(counts):
    """Embed lossless images so the comparison also works offline."""

    def encode(pic):
        buffer = io.BytesIO()
        pic.save(buffer, "PNG", compress_level=3)
        return "data:image/png;base64," + base64.b64encode(buffer.getvalue()).decode()

    items = {}
    for item, title in ITEMS.items():
        images = {view: [encode(panel(tag, item, view)) for tag in TAGS] for view in VIEWS}
        items[item] = dict(title=title, images=images)
    template = Path(__file__).with_name("arsenal.html").read_text()
    html = template.replace("@@STATS@@", json.dumps(counts)).replace("@@BOARD@@", json.dumps(items))
    (OUT / "compare.html").write_text(html)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("views", nargs="*", metavar="VIEW", help=", ".join(VIEWS))
    parser.add_argument(
        "--gallery", action="store_true", help="Also embed all four views in compare.html"
    )
    args = parser.parse_args()
    views = args.views or list(VIEWS)
    if not set(views) <= set(VIEWS):
        parser.error("Unknown sheet. Choose from " + ", ".join(VIEWS))
    counts = stats()
    if args.gallery or set(views) & {"game", "sights"}:
        check_captures()
    for view in views:
        sheet(view, counts)
    if args.gallery:
        gallery(counts)
