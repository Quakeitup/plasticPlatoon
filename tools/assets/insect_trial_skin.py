"""Single 256-square atlas per species. Unwrapped shell plates and leg segments."""

import numpy as np
from PIL import Image

TILES = {
    "HindShell": (0, 0, 128),
    "BodyChest": (128, 0, 128),
    "HeadShield": (0, 128, 64),
    "HeadEye": (64, 128, 64),
    "Upper": (128, 128, 64),
    "Lower": (192, 128, 64),
    "Bite": (0, 192, 64),
    "Antenna": (64, 192, 64),
    "Palp": (64, 192, 64),
    "Toe": (128, 192, 64),
    "Body": (192, 192, 64),
}


def unwrap(name, xyz, faces, bones):
    key = next(k for k in TILES if name.startswith(k))
    ox, oy, size = TILES[key]
    if name in bones:
        rot, base, *_ = bones[name]
        p = ((xyz - base) @ rot)[:, [2, 0, 1]]
    elif name.endswith(("Base", "Fang")):
        p = xyz[:, [2, 0, 1]]
    else:
        p = xyz
    d = p[:, 0].round(2)
    u = (d - d.min()) / np.ptp(d)
    v = np.empty(len(d))
    for level in np.unique(d):
        ring = d == level
        yz = p[ring, 1:]
        yz = (yz - yz.mean(axis=0)) / np.maximum(np.ptp(yz, axis=0), 0.0001)
        v[ring] = 0.5 + np.arctan2(yz[:, 0], yz[:, 1]) / (2 * np.pi)
    uv = np.column_stack((u, v))[faces]
    caps = np.ptp(d[faces], axis=1) < 0.001
    # Cross the underside seam without stretching a marking over the belly.
    seam = np.ptp(uv[:, :, 1], axis=1) > 0.55
    t = uv[:, :, 1]
    t[seam[:, None] & (t < 0.45)] += 1
    # Continue the final edge colour over the end caps.
    if key == "HeadEye":
        # A single specular spot on the front/outside hemisphere.
        s = 1 if "EyeL" in name else -1
        a, b, c = xyz.T
        q = np.column_stack((s * b - 0.62 * a, -c - 0.19 * a))
        uv = ((q - q.min(axis=0)) / np.ptp(q, axis=0))[faces]
    uv = np.clip(uv, 0, 1)
    return (uv * (size - 8) + [ox + 4, oy + 4]) / 256, caps


def texture(bug):
    ant = bug == "ant"
    image = np.zeros((256, 256, 3))
    for key, (x, y, size) in TILES.items():
        if (ant and key == "Palp") or (not ant and key == "Antenna"):
            continue
        j, i = np.mgrid[:size, :size]
        u = (i - 3.5) / (size - 8)
        v = (j - 3.5) / (size - 8)
        d = abs(v - 0.5)
        grain = ((17 * i + 31 * j + i * j) % 11 - 5) * 0.5

        def fall(q, width):
            return np.exp(-((q / width) ** 2))

        def line(q, width):
            return np.clip(1.5 - abs(q) / width, 0, 1)

        def paint(mask, color):
            rgb[:] = rgb * (1 - mask[:, :, None]) + np.array(color) * mask[:, :, None]

        def shine(mask, amount):
            rgb[:] += mask[:, :, None] * np.asarray(amount)

        rgb = np.zeros((size, size, 3))
        coat = (37, 36, 39) if ant else (26, 28, 40)
        rgb[:] = coat
        shine(fall(d, 0.21), [29, 27, 26] if ant else [20, 23, 28])
        shine(fall(d - 0.096, 0.041), [14, 15, 19])
        if key == "HindShell":
            if ant:
                # Raised rear edges, thin amber sutures and paired spiracles.
                for edge in (0.17, 0.365, 0.575, 0.755, 0.885):
                    q = u - edge + 0.088 * (1 - np.cos(6.28 * d))
                    shine(fall(q + 0.037, 0.032), [21, 13, 7])
                    paint(line(q, 0.015), (14, 12, 14))
                    paint(line(q - 0.019, 0.008) * fall(d, 0.29), (167, 88, 39))
                    paint(line(np.hypot(q + 0.065, (d - 0.19) * 1.6), 0.016), (213, 134, 65))
                shine(fall(d, 0.035), -14)
            else:
                # Pinched scarlet hourglass and ivory flecks along the flanks.
                a = abs(u - 0.5)
                shape = np.maximum(a - 0.314, d - 0.017 - 0.25 * a)
                paint(line(shape, 0.025), [14, 12, 24])
                paint(np.clip(0.6 - shape * 130, 0, 1), [161, 16, 20])
                shine((shape < -0.013) * fall(d, 0.08), [52, 28, 13])
                for at in [0.2, 0.36, 0.64, 0.8]:
                    q = np.hypot((u - at) + 0.64 * (d - 0.164), (d - 0.164) * 1.78)
                    paint(line(q, 0.032), [17, 17, 22])
                    paint(line(q, 0.021), [209, 188, 146])
                shine(fall(d - 0.26, 0.034), -10)
        elif key in ("BodyChest", "HeadShield"):
            if ant:
                shine(fall(d, 0.29), [23, 2, -6])
                for at in [0.2, 0.68] if key == "BodyChest" else [0.16]:
                    q = u - at + 0.10 * np.cos(d * 13)
                    shine(fall(q + 0.043, 0.022), 32)
                    paint(line(q, 0.016), [24, 17, 15])
                q = d - (0.045 + 0.077 * u)
                shine(fall(q, 0.021), [35, 11, 0])
                paint(line(d, 0.009), [39, 24, 23])
                if key == "HeadShield":
                    paint(line(u - 0.845 + 0.105 * np.sin(17 * d), 0.03) * fall(d, 0.16), [161, 85, 43])
            else:
                for a in [0.12, 0.33, 0.54, 0.74]:
                    q = u - a - d * 0.62
                    shine(fall(q + 0.035, 0.018) * fall(d - 0.13, 0.12), [19, 22, 25])
                    paint(line(q, 0.016) * fall(d - 0.14, 0.09), [10, 12, 22])
                q = d - 0.026 - 0.05 * fall(u - 0.36, 0.25)
                paint(line(q, 0.012) * fall(u - 0.42, 0.33), [97, 86, 77])
                paint(line(d, 0.021) * fall(u - 0.55, 0.2), [145, 20, 25])
        elif key == "HeadEye":
            radius = np.hypot(u - 0.48, v - 0.49)
            rgb[:] = [9, 8, 9] if ant else [86, 5, 15]
            shine(fall(radius, 0.39), [15, 12, 10] if ant else [142, 16, 19])
            shine(fall(v - 0.72, 0.123) * fall(u - 0.54, 0.36), [77, 37, 8] if ant else [26, 60, 14])
            if ant:
                facets = ((i // 5 + (j // 4) * 3) % 5) * 2.1
                shine(facets, 1)
            paint(line(radius - 0.448, 0.024), [141, 70, 28] if ant else [18, 12, 18])
            paint(line(np.hypot(u - 0.33, v - 0.28), 0.085), [255, 238, 192])
            paint(line(np.hypot(u - 0.51, v - 0.22), 0.033), [255, 225, 182])
        elif key in ("Upper", "Lower", "Palp", "Antenna"):
            upper = key == "Upper"
            t = 1 - u if upper else u
            shine(fall(d - 0.23, 0.04), 15)
            shine(fall(t, 0.16), -14)
            paint(line(t - 0.135, 0.069), [114, 53, 21] if ant else [159, 24, 26])
            paint(line(t - 0.186, 0.014), [205, 135, 67] if ant else [230, 79, 42])
            for at in [0.042, 0.23, 0.78]:
                paint(line(t - at, 0.019), [19, 15, 18])
            paint(line(t - 0.737, 0.016), [111, 74, 44] if ant else [124, 111, 97])
            if key == "Antenna":
                shine((u > 0.6) * np.sin(u * 72), 11)
                paint(np.clip((u - 0.74) * 6, 0, 1), [169, 83, 32])
        elif key == "Bite":
            if ant:
                rgb[:] = [83, 37, 16]
                shine(fall(d, 0.21), [95, 47, 11])
                paint(np.clip((u - 0.54) * 2.1, 0, 1), [24, 13, 9])
                shine(fall(d - 0.13, 0.04), [41, 27, 11])
                paint(line(u - 0.21, 0.028), [70, 29, 14])
            else:
                paint(np.clip((0.58 - u) * 16, 0, 1), [192, 155, 107])
                shine(fall(u - 0.24, 0.17), [36, 47, 60])
                paint(line(u - 0.605, 0.036), [12, 10, 17])
                paint(line(u - 0.67, 0.024), [150, 27, 22])
        else:
            shine(fall(u - 0.5, 0.4), [7, -5, -8] if ant else [-9, -10, -12])
            paint(line(u - 0.42, 0.04), [16, 14, 18])
        # Calibrate against the high gain of the GL3 sandbox lights.
        gain = 0.49 if ant else 0.46
        if key == "HeadEye":
            gain = 0.58
        elif key == "Bite":
            gain = 0.42 if ant else 0.31
        rgb *= gain
        shine(grain, 0.6)
        image[y : y + size, x : x + size] = rgb
    return Image.fromarray(np.clip(image, 0, 255).astype(np.uint8))
