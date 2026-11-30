#!/usr/bin/env python3
# Mirror's Edge: Switch button glyphs for the game's button font (UI_Fonts_Xbox.UI_Fonts_XboxButtons), from Xelu's
# Free Controller & Key Prompts (CC0, https://thoseawesomeguys.com/prompts/). Writes
# app/src/me/mirrorsedge_switch_buttons.inc: the two font pages (256x256 DXT5, host order, untiled) with a Switch
# glyph in every cell the font uses, which the native renderer puts in place of the Xbox pages
# (mirrorsedge_switch_buttons, masseffect_native_draws.cpp). Nothing of the game's is in them: the cell rects come
# from the font's character table (Startup_int.xxx, export 1413), the glyphs are Xelu's.
#   tools/me_switch_buttons.py <Xelu zip> [preview.png]
# Needs Pillow and ImageMagick (magick or convert) for the DXT5 encoding.
import io, os, shutil, struct, subprocess, sys, tempfile, zipfile
from PIL import Image, ImageDraw

# Cell rects (x, y, w, h) of the font's characters on each page. The large page is the 720p and 1080p one (two
# textures with the same content), the small one the 480p.
LARGE = {'A': (0, 0, 32, 32), 'B': (32, 0, 32, 32), 'X': (64, 0, 32, 32), 'Y': (96, 0, 32, 32),
         'LB': (128, 0, 32, 32), 'RB': (160, 0, 32, 32), 'LT': (192, 0, 32, 32), 'RT': (224, 0, 32, 32),
         'Back': (0, 32, 32, 33), 'Start': (32, 32, 32, 33),
         'L': (64, 33, 42, 32), 'R': (112, 33, 42, 32), 'H': (160, 33, 42, 32), 'V': (208, 33, 42, 32)}
SMALL = {'A': (0, 0, 16, 16), 'B': (16, 0, 16, 16), 'X': (32, 0, 16, 16), 'Y': (48, 0, 16, 16),
         'LB': (64, 0, 16, 16), 'RB': (80, 0, 16, 16), 'LT': (96, 0, 16, 16), 'RT': (112, 0, 16, 16),
         'Back': (0, 16, 16, 16), 'Start': (16, 16, 16, 16),
         'L': (32, 17, 22, 17), 'R': (56, 17, 22, 17), 'H': (80, 17, 22, 17), 'V': (104, 17, 22, 17)}
# Which Switch glyph goes in each Xbox cell. Face buttons by position (the default, input_xbox_layout = true: the
# button where the Xbox has A is the Switch's B); the renderer swaps the A/B and X/Y cells for the by-letter layout.
GLYPH = {'A': 'Switch_B', 'B': 'Switch_A', 'X': 'Switch_Y', 'Y': 'Switch_X',
         'LB': 'Switch_LB', 'RB': 'Switch_RB', 'LT': 'Switch_LT', 'RT': 'Switch_RT',
         'Back': 'Switch_Minus', 'Start': 'Switch_Plus',
         'L': 'Switch_Left_Stick', 'R': 'Switch_Right_Stick', 'H': 'Switch_Left_Stick', 'V': 'Switch_Left_Stick'}
# H and V (the stick left/right, up/down): white arrows on two of the stick's four notches (100x100 glyph space).
ARROWS = {'H': [[(4, 50), (30, 33), (30, 67)], [(96, 50), (70, 33), (70, 67)]],
          'V': [[(50, 4), (33, 30), (67, 30)], [(50, 96), (33, 70), (67, 70)]]}
BRIGHTER = 1.65  # Xelu's grey glyphs are dark on the game's dark screens: the letters come out white
PAGE = 256


def glyph(z, cell):
    im = Image.open(io.BytesIO(z.read('Switch/%s.png' % GLYPH[cell]))).convert('RGBA')
    if cell in ARROWS:
        big = im.resize((400, 400), Image.LANCZOS)
        d = ImageDraw.Draw(big)
        for tri in ARROWS[cell]:
            d.polygon([(x * 4, y * 4) for x, y in tri], fill=(255, 255, 255, 255), outline=(27, 27, 27, 255),
                      width=10)
        im = big.resize((100, 100), Image.LANCZOS)
    r, g, b, a = im.split()
    r, g, b = (c.point(lambda v: min(255, int(v * BRIGHTER + 0.5))) for c in (r, g, b))
    im = Image.merge('RGBA', (r, g, b, a))
    return im.crop(im.getbbox())


def page(z, cells):
    out = Image.new('RGBa', (PAGE, PAGE), (0, 0, 0, 0))
    for cell, (x, y, w, h) in cells.items():
        im = glyph(z, cell)
        s = min(w / im.width, h / im.height)
        gw, gh = max(1, round(im.width * s)), max(1, round(im.height * s))
        # Premultiplied while scaled: no dark fringes from the transparent texels.
        small = im.convert('RGBa').resize((gw, gh), Image.LANCZOS)
        out.paste(small, (x + (w - gw) // 2, y + (h - gh) // 2))
    return out.convert('RGBA')


def dxt5(im):
    tool = shutil.which('magick') or shutil.which('convert')
    if not tool:
        sys.exit('ImageMagick (magick or convert) is needed for the DXT5 encoding')
    with tempfile.TemporaryDirectory() as t:
        src, dst = os.path.join(t, 'page.png'), os.path.join(t, 'page.dds')
        im.save(src)
        subprocess.run([tool, src, '-define', 'dds:compression=dxt5', '-define', 'dds:mipmaps=0',
                        '-define', 'dds:cluster-fit=true', dst], check=True)
        data = open(dst, 'rb').read()
    assert data[:4] == b'DDS ' and data[84:88] == b'DXT5', 'not a DXT5 DDS'
    body = data[128:]
    assert len(body) == PAGE * PAGE, len(body)
    return body


def rows_used(cells):
    return (max(y + h for x, y, w, h in cells.values()) + 3) // 4


def c_array(name, data):
    lines = ['alignas(16) constexpr uint8_t %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 24):
        lines.append('    ' + ', '.join('0x%02x' % v for v in data[i:i + 24]) + ',')
    lines.append('};')
    return '\n'.join(lines)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__ or 'usage: me_switch_buttons.py <Xelu zip> [preview.png]')
    z = zipfile.ZipFile(sys.argv[1])
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parts, previews = [], []
    for name, cells in (('kSwitchButtonsLarge', LARGE), ('kSwitchButtonsSmall', SMALL)):
        im = page(z, cells)
        body = dxt5(im)
        rows = rows_used(cells)
        # Only the block rows with cells: the rest of the page is transparent (the renderer fills it with all-zero
        # DXT5 blocks, alpha 0).
        assert im.getchannel('A').crop((0, rows * 4, PAGE, PAGE)).getbbox() is None, name
        parts.append(c_array(name, body[:rows * 64 * 16]))
        hdr = struct.pack('<4sIIIIIII44sIIIIIIIIIIIII', b'DDS ', 124, 0x81007, PAGE, PAGE, len(body), 0, 1, b'\0' * 44,
                          32, 4, int.from_bytes(b'DXT5', 'little'), 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
        previews.append(Image.open(io.BytesIO(hdr + body)).convert('RGBA'))
    out = os.path.join(root, 'app', 'src', 'me', 'mirrorsedge_switch_buttons.inc')
    with open(out, 'w', newline='\n') as f:
        f.write('// Made by tools/me_switch_buttons.py from Xelu\'s Free Controller & Key Prompts (CC0): do not edit.\n'
                '// The Switch pages of the game\'s button font, block rows from the top (DXT5, host order, untiled).\n')
        f.write('\n\n'.join(parts) + '\n')
    print('wrote', out)
    if len(sys.argv) > 2:
        w = PAGE * 3
        sheet = Image.new('RGBA', (w * 2, 80 * 3 * 2), (80, 80, 80, 255))
        light = Image.new('RGBA', (w, 80 * 3), (235, 235, 235, 255))
        for i, p in enumerate(previews):
            crop = p.crop((0, 0, PAGE, 80)).resize((w, 240), Image.NEAREST)
            sheet.alpha_composite(crop, (i * w, 0))
            l = light.copy()
            l.alpha_composite(crop)
            sheet.alpha_composite(l, (i * w, 240))
        sheet.save(sys.argv[2])
        print('preview', sys.argv[2])


if __name__ == '__main__':
    main()
