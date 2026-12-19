"""Assemble matched model renders and game screenshots for vehicle review."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

BUILD = Path(__file__).resolve().parents[2] / 'build'
OUT = BUILD / 'vehicle-review'
WHITE, GOLD, MINT = '#fff7df', '#ffca62', '#b7ccca'
PANEL, BACK = '#233a39', '#102221'


def font(size, mono=False):
    face = 'UbuntuMono-B' if mono else 'Ubuntu-B'
    return ImageFont.truetype(f'/usr/share/fonts/truetype/ubuntu/{face}.ttf', size)


def page(title, source, pairs, filename, labels=('BEFORE', 'AFTER'), studio=False, out=OUT):
    w, h = pairs[0][1][0].size
    margin, gap, top = 36, 16, 102
    step = h + 78
    image = Image.new('RGBA', (w*2+2*margin+gap, top+step*len(pairs)+margin), BACK)
    d = ImageDraw.Draw(image)
    d.text((margin, 23), 'PLASTIC PLATOON', GOLD, font(23, True))
    d.text((margin, 46), title, WHITE, font(46))
    d.text((image.width-margin, 87), source, MINT, font(24, True), anchor='rs')
    for row, (label, pair, costs) in enumerate(pairs):
        y = top + row*step
        for col, (picture, column) in enumerate(zip(pair, labels)):
            x = margin + col*(w+gap)
            d.rounded_rectangle((x, y+20, x+w-1, y+step-1), 14, PANEL)
            d.text((x+19, y+49), label, WHITE, font(28), anchor='lm')
            cost = f'{costs[col]:,} TRIANGLES    /    ' if costs else ''
            d.text((x+w-20, y+49), cost+column, GOLD if col else MINT, font(23, True), anchor='rm')
            if studio:
                alpha = picture.getchannel('A')
                left, upper, right, lower = alpha.getbbox()
                if min(left, upper, w-right, h-lower) < 5:
                    raise ValueError(f'Clipping in {label} {column}')
                shadow = Image.new('RGBA', (w, h), (0, 9, 12))
                shadow.putalpha(alpha.filter(ImageFilter.GaussianBlur(11)).point(lambda k: .52*k))
                image.alpha_composite(shadow, (x+1, y+87))
                image.alpha_composite(picture, (x, y+74))
            else:
                image.paste(picture, (x, y+78))
    image.convert('RGB').save(out / filename)


def shot(folder, view, dials=False):
    path = OUT / folder
    run = json.loads((path / 'report.json').read_text())
    if not run['completed'] or view not in run['views']:
        raise ValueError(f'Incomplete capture in {folder}')
    with Image.open(path / 'screenshots' / (view+'.png')) as src:
        if dials:
            # Keep the gauge markings at the native pixel scale in the
            # takeoff comparison. All three captures use the same pilot pose.
            if src.size != (1280, 800):
                raise ValueError('Use 1280x800 for the dial comparison')
            return src.crop((200, 354, 1080, 698))
        return src.resize((880, 550), Image.Resampling.LANCZOS)


def studio_rows(out, labels):
    src = Image.open(out / 'sheet.png').convert('RGBA')
    stats = json.loads((out / 'counts.json').read_text())
    w, h = src.width//2, src.height//2
    rows = []
    for i, (key, title) in enumerate(labels):
        pair = [src.crop((x, i*h, x+w, i*h+h)) for x in (0, w)]
        rows.append((title, pair, stats[key]))
    return rows


def aircraft():
    out = BUILD / 'aircraft-review'
    labels = [('boss', 'Boss helicopter'), ('dropship', 'Friendly transport')]
    page('Boss helicopter & friendly transport', 'GAME MODELS    /    MATCHED SCALE',
         studio_rows(out, labels), 'aircraft.png', studio=True, out=out)
    folders = [out / 'qa' / version for version in ('before', 'after')]
    runs = [json.loads((folder / 'report.json').read_text()) for folder in folders]
    if not all(r['passed'] for r in runs) or runs[0]['mission_sha256'] != runs[1]['mission_sha256']:
        raise ValueError('Capture both releases in the same test range')
    if runs[0]['renderer'] != runs[1]['renderer']:
        raise ValueError('Use the same renderer for both releases')
    source = 'IN GAME    /    ' + runs[0]['renderer'].upper()

    def row(view, label):
        pair = []
        for folder in folders:
            with Image.open(folder / 'screenshots' / (view + '.png')) as picture:
                pair.append(picture.resize((880, 550), Image.Resampling.LANCZOS))
        return label, pair, None

    page('Test range', source, [row(key+'-front', label) for key,label in labels],
         'in-game.png', out=out)
    page('Armor & battle damage', source,
         [row('boss-side', 'Full health'), row('damaged-side', 'Below half health'),
          row('damaged-front', 'Damaged canopy')], 'damage.png', out=out)
    page('Side & rear views', source,
         [row(key+'-'+angle, label) for key,label in labels for angle in ('side','rear')],
         'profiles.png', out=out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--aircraft', action='store_true')
    if parser.parse_args().aircraft:
        return aircraft()
    labels = [('tank', 'Heavy tank'), ('helicopter', 'Attack helicopter')]
    rows = studio_rows(OUT, labels)
    parked = [(title, [shot(f'gl3-{version}-{key}', key) for version in ('before', 'after')], None)
              for key, title in labels]
    page('Heavy tank & attack helicopter', 'GAME MODELS    /    MATCHED SCALE', rows,
         'vehicles.png', studio=True)
    page('Parked vehicles', 'IN GAME    /    GL3', parked, 'parked.png')
    cabin = []
    for view, title in [('seat', 'Pilot seat'), ('instruments', 'Instrument panel'), ('chin', 'Lower window')]:
        cabin.append((title, [shot(folder, view) for folder in ('cockpit-before', 'flight-after-gl1')], None))
    page('H-17 cockpit', 'IN GAME    /    GL1', cabin[:2], 'cockpit.png')
    page('H-17 cockpit', 'IN GAME    /    GL1', cabin, 'full-cockpit.png')
    flight = [(label, [shot('flight-after-'+engine, view, dials=True) for view in ('instruments', 'climb')], None)
              for label, engine in [('GL1', 'gl1'), ('GL3', 'gl3'), ('Software', 'soft')]]
    page('Speed & climb rate', 'IN GAME    /    H-17', flight, 'flight.png', labels=('PARKED', 'CLIMBING'))


if __name__ == '__main__':
    main()
