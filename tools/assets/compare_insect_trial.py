"""Compare the isolated GL3 screenshots with exactly matched poses and camera positions."""

import json
from PIL import Image, ImageDraw
from compare_vehicles import font, MINT, WHITE, GOLD, PANEL, BACK
from build_insect_trial import OUT, BUILDERS, MODELS
from md2_assets import ROOT, MD2


def verify():
    current, trial = [json.loads((OUT / f / "report.json").read_text()) for f in ("current", "proposed")]
    assert len(current) == 46 and current.keys() == trial.keys()
    for name, ref in current.items():
        test = trial[name]
        assert ref["body"] == test["body"], name
        for key in ["origin", "view"]:
            assert ref["camera"][key] == test["camera"][key], (
                name,
                key,
                ref["camera"][key],
                test["camera"][key],
            )


def panel(view, title, animated=False):
    w, h = (544, 340) if animated else (800, 500)
    margin, gap, head, band = (16, 12, 68, 40) if animated else (24, 18, 104, 56)
    width = 2 * (margin + w) + gap
    page = Image.new("RGB", (width, head + 2 * (band + h) + margin + gap), BACK)
    canvas = ImageDraw.Draw(page)
    canvas.text(
        (margin, head * 0.13), "PLASTIC PLATOON     /     BESTIARY", GOLD, font(int(head * 0.225), True)
    )
    canvas.text((margin, head * 0.42), title, WHITE, font(int(head * 0.412)))
    hint = "GL3    /    MATCHED POSES" if animated else "IN GAME    /    MATCHED CAMERAS    /    GL3"
    canvas.text((width - margin, head * 0.78), hint, MINT, font(int(head * 0.224), True), anchor="rs")
    for row, bug in enumerate(BUILDERS):
        y = head + row * (h + band + gap)
        for col, name in enumerate(("current", "proposed")):
            x = margin + col * (w + gap)
            canvas.rounded_rectangle((x, y, x + w - 1, y + band + 12), 10, PANEL)
            canvas.text((x + 15, y + band // 2), bug.capitalize(), WHITE, font(int(band * 0.51)), anchor="lm")
            info = ""
            if not animated:
                base = OUT / "legacy" if col == 0 else ROOT
                data = MD2.read((base / "baseq2" / MODELS / bug / "tris.md2").read_bytes())
                info = f"{data.header[8]:,} TRIANGLES    /    "
            canvas.text(
                (x + w - 16, y + band // 2),
                info + ("LEGACY" if col==0 else "INSTALLED"),
                GOLD if col else MINT,
                font(int(band * 0.41), True),
                anchor="rm",
            )
            image = Image.open(OUT / name / (bug + "-" + view + ".png")).convert("RGB")
            assert image.size == (960, 600)
            page.paste(image.resize((w, h), Image.Resampling.LANCZOS), (x, y + band))
    return page


if __name__ == "__main__":
    verify()
    for view, label, stem in [
        ("three", "Ant and spider", "lineup"),
        ("face", "Attack windup", "windup"),
        ("back", "Shell markings", "shells"),
    ]:
        panel(view, label).save(OUT / (stem + ".png"))
    frames = [panel("walk" + str(i), "Walk cycle" if i < 12 else "Bite attack", True) for i in range(20)]
    # Keep the background palette steady through the loop.
    sample = Image.new("RGB", (5 * 320, 4 * 240))
    for i, frame in enumerate(frames):
        sample.paste(frame.resize((320, 240)), (i % 5 * 320, i // 5 * 240))
    palette = sample.quantize(256)
    frames = [f.quantize(palette=palette, dither=Image.Dither.NONE) for f in frames]
    sequence = frames[:12] + frames[:12] + frames[12:]
    sequence[0].save(
        OUT / "motion.gif",
        save_all=True,
        append_images=sequence[1:],
        loop=0,
        duration=[100] * 31 + [520],
        optimize=True,
    )
