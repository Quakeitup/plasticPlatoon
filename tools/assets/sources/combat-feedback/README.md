# Combat feedback artwork

The low-health vignette and directional damage indicator were generated with OpenAI ImageGen using Plastic Platoon’s provisional HUD textures as references. The full-resolution vignette is checked in as [vignette.png](../../../../baseq2/pics/fb/vignette.png). The full-resolution damage indicator is [damage-indicator-source.png](damage-indicator-source.png). The project asset license applies.

## Build the runtime indicator

Run from the repository root. The alpha padding centers the indicator so it can rotate around its midpoint without distortion.

```sh
ffmpeg -i tools/assets/sources/combat-feedback/damage-indicator-source.png \
  -vf 'format=rgba,scale=256:128:flags=area,pad=256:256:0:64:color=black@0' \
  -frames:v 1 -threads 1 -update 1 baseq2/pics/fb/damage_indicator.png
```

## ImageGen prompts

### Low-health vignette

> Use case: precise-object-edit. Edit the supplied Plastic Platoon low-health vignette into a production-ready RGBA game overlay. Keep its function as a crimson warning that wraps all four edges of the screen, and upgrade the visual: restrained, dark red with a warm crimson inner glow, stronger at the four corners, gently irregular translucent wisps with fine soft texture. The anxious pulse will be added in the game; this is one still texture. Use a square, full-bleed canvas because the game stretches it over each viewport. Place all visible material in a narrow outer border, mostly the outer 12–18 percent on each side, with subtle variation along the edges and a smooth gradual fade to true zero alpha. Use a genuinely transparent background and keep the entire central 60 percent fully transparent, so the crosshair and level show through unchanged. The visible border must remain translucent, with red color in the pixels and coverage represented by the alpha channel. No opaque backing, drawn checkerboard, white halo, black vignette, gore, blood droplets, scratches, hard lines, scenery, text, or other HUD symbols. Show only the overlay itself.

### Directional damage indicator

> Use case: precise-object-edit. Redesign the supplied red directional damage chevron for Plastic Platoon as one production-ready 2D HUD sprite on a genuinely transparent background. Supply a single centered, wide, shallow arc with tapered wings and one short arrow point aimed straight up at twelve o’clock. The silhouette should read instantly when drawn about 42 pixels wide. Render an assertive crimson body, a thin brighter scarlet inner ridge and a restrained dark-red outline so it reads on light and dark game scenes. A touch of soft red light near the mark and subtle molded-plastic detail are enough. The tip is centered and the arc subtly bows upward at the middle like a small shield crest; maintain strong, balanced left and right wings. Unlike the position in the edit reference, put the art in the middle of the square and make it use roughly 75–85% of the canvas width and no more than 35% of its height. Keep generous fully transparent padding. Deliver only this one mark. Avoid long arrows, repeated marks, targets, crosshairs, frames, scenery, text, checkerboard, black backing, bloom that reaches the canvas edge, faces and gore.
