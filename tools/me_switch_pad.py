#!/usr/bin/env python3
# Mirror's Edge: the Controls screen's picture (TdUIResources_Xbox.360Pad, 1024x1024 DXT5: an Xbox 360 pad and the
# lines from the labels' brackets to its buttons) redrawn with a Switch in handheld mode. Writes a DDS (1024x1024
# DXT5, no mips) for the SD card, beside the NRO as switch_pad.dds: the native renderer puts it in place of the Xbox
# picture (MirrorsEdgeSwitchTextures, mirrorsedge_native_hooks.cpp). Nothing of the game's is used: the brackets are
# redrawn at the places the labels are printed. The photo is not in the repository (it is Nintendo's product shot):
#   tools/me_switch_pad.py <photo> <Xelu zip> <out.dds> [preview.png]
# The button places below are for the owner's photo (447x447, the white OLED model on white, front view).
# Needs Pillow and ImageMagick (magick or convert).
import io, os, shutil, subprocess, sys, tempfile, zipfile
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE = 1024
# The labels' brackets (texture texels), as the game prints the labels: top and bottom rows of four, right column of
# four. Lines are 2 texels wide, with 2-texel ticks at the ends towards the label.
TOP = [(1, 204), (222, 416), (433, 628), (645, 849)]       # y 101-102, ticks up to 89
RIGHT = [(176, 248), (262, 334), (346, 418), (432, 504)]   # x 563-564, ticks right to 574
BOTTOM = [(1, 205), (222, 416), (434, 628), (645, 849)]    # y 579-580, ticks down to 589
# Where the device goes: left edge, width, vertical centre.
DEVICE_X, DEVICE_W, DEVICE_CY = 15, 530, 330
# The photo's buttons (photo pixels; dark blobs of the 447x447 shot) and their radii.
PHOTO = {'minus': (78.0, 160.5, 5), 'lstick': (62.4, 184.6, 12), 'plus': (367.9, 160.4, 5),
         'X': (383.7, 173.0, 5.5), 'Y': (371.3, 184.7, 5.5), 'A': (396.0, 184.5, 5.5), 'B': (383.8, 196.4, 5.5),
         'rstick': (383.7, 228.2, 12)}
BADGE = 48  # the shoulder buttons are on the top edge, out of sight: Xelu's L / ZL / ZR / R glyphs above it
BADGES = {'Switch_LB': (32, 186), 'Switch_LT': (84, 186), 'Switch_RT': (478, 186), 'Switch_RB': (530, 186)}
BRIGHTER = 1.65  # as tools/me_switch_buttons.py


def cutout(path):
    """The photo with its white background made transparent (flood fill from the corner), cropped to the device."""
    im = Image.open(path).convert('RGB')
    near_white = ImageChops.darker(ImageChops.darker(*[c.point(lambda v: 255 if v >= 248 else 0)
                                                       for c in im.split()[:2]]),
                                   im.split()[2].point(lambda v: 255 if v >= 248 else 0))
    ImageDraw.floodfill(near_white, (0, 0), 128)
    alpha = near_white.point(lambda v: 0 if v == 128 else 255).filter(ImageFilter.GaussianBlur(0.5))
    out = im.convert('RGBA')
    out.putalpha(alpha)
    box = alpha.point(lambda v: 255 if v > 128 else 0).getbbox()
    return out, box


def routes(T):
    """The lines, one per label, from its bracket to its button (or badge). Every bracket's labels, in the game's
    order: top L / ZL / ZR / R (up action, down action, attack, turn 90/180); right X / A / B / Y (the Xbox's Y / B /
    A / X: pick up, hint, use, reaction time; face buttons by position, input_xbox_layout); bottom left stick, minus,
    plus, right stick (move, objectives, pause, look)."""
    def edge(name, toward):  # the point of the button's rim facing `toward`
        x, y, r = T[name]
        dx, dy = toward[0] - x, toward[1] - y
        n = (dx * dx + dy * dy) ** 0.5
        return (x + r * dx / n, y + r * dy / n)
    top = BADGE // 2
    by = {k: v[1] - top for k, v in BADGES.items()}
    xx, xy, xr = T['X']
    ax, ay, ar = T['A']
    bx, bly, br = T['B']
    yx, yy, yr = T['Y']
    rx, ry, rr = T['rstick']
    px, py, pr = T['plus']
    mx, my, mr = T['minus']
    gap = (bly + br + ry - rr) / 2  # between B and the right stick
    return [
        [(32, 102), (32, by['Switch_LB'])],
        [(230, 102), (230, 130), (84, 130), (84, by['Switch_LT'])],
        [(478, 102), (478, by['Switch_RT'])],
        [(650, 102), (650, 130), (530, 130), (530, by['Switch_RB'])],
        [(563, 212), (532, 212), edge('X', (532, 212))],
        [(563, round(ay)), (ax + ar, round(ay))],
        [(563, 382), (552, 382), (552, bly + 5), (bx + (br * br - 25) ** 0.5, bly + 5)],
        [(563, 468), (530, 468), (530, gap), (yx, gap), (yx, yy + yr)],
        [(110, 579), (110, 300), edge('lstick', (110, 300))],
        [(230, 579), (230, round(my)), (mx + mr + 2, round(my))],
        [(440, 579), (440, round(py)), (px - pr - 2, round(py))],
        [(739, 579), (739, 520), (round(rx), 520), (round(rx), ry + rr)],
    ]


def brackets(d):
    for a, b in TOP:
        d.rectangle([a, 101, b, 102], fill=255)
        d.rectangle([a, 89, a + 1, 102], fill=255)
        d.rectangle([b - 1, 89, b, 102], fill=255)
    for a, b in RIGHT:
        d.rectangle([563, a, 564, b], fill=255)
        d.rectangle([563, a, 574, a + 1], fill=255)
        d.rectangle([563, b - 1, 574, b], fill=255)
    for a, b in BOTTOM:
        d.rectangle([a, 579, b, 580], fill=255)
        d.rectangle([a, 579, a + 1, 589], fill=255)
        d.rectangle([b - 1, 579, b, 589], fill=255)


def glyph(z, name):
    im = Image.open(io.BytesIO(z.read('Switch/%s.png' % name))).convert('RGBA')
    r, g, b, a = im.split()
    r, g, b = (c.point(lambda v: min(255, int(v * BRIGHTER + 0.5))) for c in (r, g, b))
    im = Image.merge('RGBA', (r, g, b, a))
    im = im.crop(im.getbbox())
    s = BADGE / max(im.size)
    return im.convert('RGBa').resize((round(im.width * s), round(im.height * s)), Image.LANCZOS).convert('RGBA')


def picture(photo, z):
    device, (x0, y0, x1, y1) = cutout(photo)
    s = DEVICE_W / (x1 - x0)
    h = round((y1 - y0) * s)
    top = DEVICE_CY - h // 2
    T = {k: (DEVICE_X + (x - x0) * s, top + (y - y0) * s, r * s) for k, (x, y, r) in PHOTO.items()}
    out = Image.new('RGBA', (SIZE, SIZE), (0, 0, 0, 0))
    # Premultiplied while scaled: no white fringe from the transparent background.
    small = device.crop((x0, y0, x1, y1)).convert('RGBa').resize((DEVICE_W, h), Image.LANCZOS).convert('RGBA')
    out.alpha_composite(small, (DEVICE_X, top))
    for name, (cx, cy) in BADGES.items():
        g = glyph(z, name)
        out.alpha_composite(g, (cx - g.width // 2, cy - g.height // 2))
    # The lines as the game draws them: white, a faint dark rim, a soft shadow to the lower right.
    lines = Image.new('L', (SIZE, SIZE), 0)
    d = ImageDraw.Draw(lines)
    brackets(d)
    for path in routes(T):
        d.line(path, fill=255, width=3, joint='curve')
    rim = lines.filter(ImageFilter.MaxFilter(3))
    shadow = ImageChops.offset(lines.filter(ImageFilter.MaxFilter(3)), 2, 2).filter(ImageFilter.GaussianBlur(1))
    black = Image.new('RGBA', (SIZE, SIZE), (0, 0, 0, 0))
    black.putalpha(shadow.point(lambda v: v * 74 // 255))
    out.alpha_composite(black)
    black.putalpha(rim.point(lambda v: v * 61 // 255))
    out.alpha_composite(black)
    white = Image.new('RGBA', (SIZE, SIZE), (255, 255, 255, 0))
    white.putalpha(lines)
    out.alpha_composite(white)
    return out


def main():
    if len(sys.argv) < 4:
        sys.exit('usage: me_switch_pad.py <photo> <Xelu zip> <out.dds> [preview.png]')
    im = picture(sys.argv[1], zipfile.ZipFile(sys.argv[2]))
    tool = shutil.which('magick') or shutil.which('convert')
    if not tool:
        sys.exit('ImageMagick (magick or convert) is needed for the DXT5 encoding')
    with tempfile.TemporaryDirectory() as t:
        src = os.path.join(t, 'pad.png')
        im.save(src)
        subprocess.run([tool, src, '-define', 'dds:compression=dxt5', '-define', 'dds:mipmaps=0',
                        '-define', 'dds:cluster-fit=true', sys.argv[3]], check=True)
    data = open(sys.argv[3], 'rb').read()
    assert data[:4] == b'DDS ' and data[84:88] == b'DXT5' and len(data) == 128 + SIZE * SIZE, 'not the DDS expected'
    print('wrote', sys.argv[3])
    if len(sys.argv) > 4:
        view = Image.new('RGBA', (SIZE, SIZE), (214, 226, 236, 255))  # about the Controls screen's backdrop
        view.alpha_composite(Image.open(sys.argv[3]).convert('RGBA'))
        view.crop((0, 60, 900, 620)).convert('RGB').save(sys.argv[4])
        print('preview', sys.argv[4])


if __name__ == '__main__':
    main()
