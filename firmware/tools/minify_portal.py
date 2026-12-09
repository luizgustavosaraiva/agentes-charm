"""Minifica o portal do modo de configuração (ports/esp32/portal.html) para a flash: tira comentários, recuo e
espaços que não mudam nada, e grava também a versão em gzip (<saída>.gz), que o aparelho entrega com
Content-Encoding: gzip (todo navegador de celular aceita). O fonte continua legível; o firmware embute só o .gz.
Uso: python tools/minify_portal.py <entrada> <saída>
"""
import gzip
import re
import sys

src, out = sys.argv[1], sys.argv[2]
html = open(src, encoding="utf-8").read()

def css(block: str) -> str:
    block = re.sub(r"/\*.*?\*/", "", block, flags=re.S)
    block = re.sub(r"\s+", " ", block)
    block = re.sub(r"\s*([{};:,>])\s*", r"\1", block)
    return block.replace(";}", "}").strip()

def js(block: str) -> str:
    lines = []
    for line in block.split("\n"):
        s = line.strip()
        if not s or s.startswith("//"):
            continue  # só comentários de linha inteira: uma URL dentro de string fica intacta
        lines.append(s)
    return "\n".join(lines)  # as quebras ficam: o JavaScript depende delas sem ponto e vírgula

html = re.sub(r"<!--.*?-->", "", html, flags=re.S)
html = re.sub(r"(<style>)(.*?)(</style>)", lambda m: m[1] + css(m[2]) + m[3], html, flags=re.S)
parts = re.split(r"(<script>.*?</script>)", html, flags=re.S)
for i, p in enumerate(parts):
    if p.startswith("<script>"):
        parts[i] = "<script>" + js(p[8:-9]) + "</script>"
    else:
        p = re.sub(r">\s+<", "><", p)
        parts[i] = re.sub(r"\s{2,}", " ", p)
min_html = "".join(parts).strip() + "\n"
open(out, "w", encoding="utf-8").write(min_html)
packed = gzip.compress(min_html.encode(), compresslevel=9, mtime=0)  # mtime 0: o mesmo binário a cada compilação
open(out + ".gz", "wb").write(packed)
print(f"portal: {len(open(src, encoding='utf-8').read().encode())} -> {len(min_html.encode())} -> {len(packed)} bytes (gzip)")
