"""Rasterize the 18 px notification font: ASCII, CJK punctuation and the 3755 common GB2312 characters at 4 bpp."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
LINE_HEIGHT, BASE_LINE = 23, 6  # same metrics as font18, so labels line up with the rest of the UI


def gb2312(first, last):
    out = []
    for a in range(first, last + 1):
        for b in range(0xA1, 0xFF):
            try:
                out.append(bytes([a, b]).decode('gb2312'))
            except UnicodeDecodeError:
                pass
    return out


# GB2312 level 2 would add 3008 rare characters and 460 KB of flash.
chars = sorted(set(chr(c) for c in range(32, 127)) | set(gb2312(0xA1, 0xA9)) | set(gb2312(0xB0, 0xD7)), key=ord)
font = ImageFont.truetype(str(ROOT / 'vendor/fonts/NotoSansSC.ttf'), 18)
font.set_variation_by_axes([500])
out = ['#include "badge_ui.h"\n']
for stem, name in [('fn', 'font_notice')]:
    bitmap, glyphs = bytearray(), ['{0}']
    for ch in chars:
        x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
        w, h = x1 - x0, y1 - y0
        im = Image.new('L', (max(1, w), max(1, h)))
        ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
        glyphs.append('{%d,%d,%d,%d,%d,%d}' % (len(bitmap), round(font.getlength(ch) * 16), w, h, x0, -y1))
        pixels = [p >> 4 for p in im.tobytes()] if w and h else []
        pixels += [0] * (len(pixels) & 1)
        bitmap += bytes(pixels[i] << 4 | pixels[i + 1] for i in range(0, len(pixels), 2))
    assert len(bitmap) < 1 << 20
    out += [f'static const uint8_t {stem}_bitmap[]={{' + ','.join(map(str, bitmap)) + '};\n',
            f'static const lv_font_fmt_txt_glyph_dsc_t {stem}_glyphs[]={{' + ','.join(glyphs) + '};\n',
            f'static const uint16_t {stem}_unicode[]={{' + ','.join(str(ord(c) - 32) for c in chars) + '};\n',
            f'static const lv_font_fmt_txt_cmap_t {stem}_map[]={{ {{.range_start=32,.range_length={ord(chars[-1]) - 31},.glyph_id_start=1,.unicode_list={stem}_unicode,.list_length={len(chars)},.type=LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}} }};\n',
            f'static lv_font_fmt_txt_dsc_t {stem}_dsc={{.glyph_bitmap={stem}_bitmap,.glyph_dsc={stem}_glyphs,.cmaps={stem}_map,.cmap_num=1,.bpp=4}};\n',
            f'const lv_font_t {name}={{.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,.get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.line_height={LINE_HEIGHT},.base_line={BASE_LINE},.dsc=&{stem}_dsc}};\n']
    print(name, len(chars), 'glyphs', len(bitmap), 'bytes')
(ROOT / 'ui/notice_font.c').write_text(''.join(out), encoding='utf-8')
