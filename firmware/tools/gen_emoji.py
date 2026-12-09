"""Gera os emoji coloridos do firmware a partir da Noto Color Emoji (SIL OFL 1.1, googlefonts/noto-emoji).

Uso: uvx --with pillow python tools/gen_emoji.py /usr/share/fonts/noto/NotoColorEmoji.ttf core/emoji.c
Só os emoji que os agentes e as pessoas mais usam: cada um custa 768 bytes de flash. O que não está aqui o firmware
pula (font.c), sem "?" nem quadradinho. Para pôr mais um, acrescente em WANT e gere de novo.
"""
import sys
from PIL import Image, ImageDraw, ImageFont

PX = 16  # o tamanho na tela: cabe na linha do corpo (19 px) sem empurrar a de baixo

WANT = (
    # rostos
    "😀😃😄😁😆😅😂🤣🙂🙃😉😊😇🥰😍🤩😘😋😛😜🤪😎🤓🥳😏😌😴🤔🤗🤭🫡🤫😐😑😶🙄😬😮😯😲😳🥺😢😭😤😠😡🤯😱😨😰😓🤒🤕🤢😵💀👻🤖"
    # mãos e gente
    "👍👎👌✌🤞🤝👏🙌👐🙏👋✋🤚💪👀👉👈👆👇☝🫶"
    # corações e marcas
    "❤🧡💛💚💙💜🖤🤍💔💯✨⭐🌟🔥💥💡🎉🎊🎁🏆🥇✅❌⚠❗❓💬🔔📌📍"
    # coisas do dia
    "📅📆⏰⏳⌛📧📩📞📱💻🖥📝📄📁📊📈📉💰💸🛒🚀✈🚗🏠🏢☕🍕🍔🍰🎂🍺🍷🎵🎶📷🎮⚽"
    # tempo e natureza
    "☀🌤⛅🌧⛈❄🌈🌙🌍🌱🌸🐶🐱"
    # setas e sinais
    "➡⬅⬆⬇↗🔄🔁➕➖✔✖🆗🆕🔒🔓🔑⚙🛠🔧"
)


def main():
    src, dest = sys.argv[1], sys.argv[2]
    font = ImageFont.truetype(src, 109)  # a Noto Color Emoji só tem o bitmap de 109 px
    codes = sorted({ord(c) for c in WANT})
    out = [
        "// Gerado por tools/gen_emoji.py a partir da Noto Color Emoji (SIL OFL 1.1). Não editar.",
        "// Cada emoji: PX*PX pixels de 3 bytes, RGB565 (byte alto, byte baixo) e alfa de 0 a 15.",
        '#include "emoji.h"',
        "",
        "static const uint8_t emoji_bits[] = {",
    ]
    table, offset = [], 0
    for code in codes:
        ch = chr(code)
        img_draw = Image.new("RGBA", (160, 160), (0, 0, 0, 0))
        ImageDraw.Draw(img_draw).text((0, 0), ch, font=font, embedded_color=True)
        box = img_draw.getbbox()
        if not box:
            print(f"sem desenho: U+{code:04X}", file=sys.stderr)
            continue
        crop = img_draw.crop(box)
        # Quadrado, centrado, reduzido com cuidado: o emoji inteiro em PX x PX.
        side = max(crop.size)
        sq = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        sq.paste(crop, ((side - crop.width) // 2, (side - crop.height) // 2))
        small = sq.resize((PX, PX), Image.LANCZOS)
        data = bytearray()
        raw = small.tobytes()
        for i in range(0, len(raw), 4):
            r, g, b, a = raw[i:i + 4]
            c = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            data += bytes((c >> 8, c & 255, round(a * 15 / 255)))
        for i in range(0, len(data), 24):
            out.append("  " + ",".join(str(x) for x in data[i:i + 24]) + ",")
        table.append((code, offset))
        offset += len(data)
    out.append("};")
    out.append("")
    out.append("static const emoji_t emoji_list[] = {")
    out += [f"  {{0x{c:X}, {o}}}," for c, o in table]
    out.append("};")
    out.append("")
    out.append(f"const emoji_set_t emoji_set = {{emoji_list, {len(table)}, emoji_bits, {PX}}};")
    open(dest, "w").write("\n".join(out) + "\n")
    print(f"{len(table)} emoji, {offset} bytes")


main()
