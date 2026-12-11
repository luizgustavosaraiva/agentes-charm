"""Gera fontes em bitmap (alfa de 4 bits) para o firmware a partir da Onest (SIL OFL 1.1),
a mesma fonte variável do agentes.chat (@fontsource-variable/onest).

Uso: uvx --with pillow --with brotli --with fonttools python tools/gen_font.py [--hd] \
       tools/fonts/onest-latin-wght-normal.woff2 core/fonts.c tools/fonts/onest-latin-ext-wght-normal.woff2

Sem --hd: as letras das telas de 240 px (uma unidade de desenho por pixel). Com --hd, em core/fonts_hd.c: as mesmas
4/3 maiores, para as telas densas. Qual jogo cada placa leva sai da densidade (a linha de texto até 2,5 mm: FONT_FITS
em core/font.h, que repete a altura da linha de cada jogo; core/screen.c avisa se ela mudar aqui).
Cobre tudo o que a Onest tem do ASCII, do Latin-1 (acentos, ² ³ × ÷ ± ½ ° € …) e da pontuação tipográfica (– — “ ” •).
O que ela não tem (≥, →, ✓…) o firmware troca por um equivalente em ASCII (font.c), nunca por "?".
"""
import sys
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

WANT = ([chr(c) for c in range(0x20, 0x7F)] + [chr(c) for c in range(0xA1, 0x100) if c != 0xAD]
        + list("–—‘’‚“”„•…€™−↑↓ŒœŠšŽžŸıƒ"))
# nome: (tamanho em px, peso). O app usa 600 na maior parte dos rótulos.
SIZES = {"font_small": (12, 500), "font_body": (14, 600), "font_title": (18, 650)}
# As de --hd, 4/3 das de cima; o emoji acompanha (16 px viram 21).
SIZES_HD = {"font_small_hd": (16, 500), "font_body_hd": (19, 600), "font_title_hd": (24, 650)}
EMOJI_PX_HD = 21


def build(files, name, spec, emoji_px=0):
    px, weight = spec
    fonts = []
    for path in files:
        f = ImageFont.truetype(path, px)
        f.set_variation_by_axes([weight])
        fonts.append((f, TTFont(path).getBestCmap()))
    ascent, descent = fonts[0][0].getmetrics()
    glyphs, data = [], bytearray()
    # Em ordem de código: o firmware acha cada letra por busca binária.
    for ch in sorted(set(WANT), key=ord):
        font = next((f for f, cmap in fonts if ord(ch) in cmap), None)
        if font is None:
            continue
        left, top, right, bottom = font.getbbox(ch)
        # Em 1/16 de pixel: arredondar cada letra a pixel inteiro acumulava erro (um "r" de 4,56 px virava 5, um
        # espaço de 3,28 virava 3), e as palavras ficavam com folgas tortas.
        adv = round(font.getlength(ch) * 16)
        w, h = max(0, right - left), max(0, bottom - top)
        offset = len(data)
        if w and h:
            img = Image.new("L", (w, h), 0)
            ImageDraw.Draw(img).text((-left, -top), ch, font=font, fill=255)
            px4 = [v >> 4 for v in img.tobytes()]
            if len(px4) % 2:
                px4.append(0)
            data += bytes((px4[i] << 4) | px4[i + 1] for i in range(0, len(px4), 2))
        glyphs.append((ord(ch), w, h, left, top, adv, offset))
    out = [f"static const uint8_t {name}_bits[] = {{"]
    for i in range(0, len(data), 24):
        out.append("  " + ",".join(str(b) for b in data[i:i + 24]) + ",")
    out.append("};")
    out.append(f"static const glyph_t {name}_glyphs[] = {{")
    for g in glyphs:
        out.append("  {%d,%d,%d,%d,%d,%d,%d}," % g)
    out.append("};")
    out.append(f"const font_t {name} = {{{name}_glyphs, {len(glyphs)}, {name}_bits, {ascent + descent}, {ascent}, {emoji_px}}};")
    return "\n".join(out)


def main():
    args = sys.argv[1:]
    hd = "--hd" in args
    args = [a for a in args if a != "--hd"]
    ttf, dest = args[0], args[1]
    files = [ttf] + args[2:]  # a primeira manda; as outras só completam o que falta nela
    parts = ['// Gerado por tools/gen_font.py%s a partir da Onest (SIL OFL 1.1). Não editar.' % (" --hd" if hd else ""),
             '#include "font.h"', ""]
    sizes, emoji_px = (SIZES_HD, EMOJI_PX_HD) if hd else (SIZES, 0)
    parts += [build(files, n, s, emoji_px) for n, s in sizes.items()]
    open(dest, "w").write("\n\n".join(parts) + "\n")


main()
