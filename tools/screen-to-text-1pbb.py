#!/bin/python3

import re

with open("drivers/fonts/font_win1252.asm") as f: txt = f.read()

bytes_list = []
for line in txt.splitlines():
    m = re.search(r"\b(?:db|defb)\b\s+(.*)", line, re.I)
    if m:
        for tok in m.group(1).split(";")[0].split(","):
            tok = tok.strip()
            if tok.startswith("0x") or tok.startswith("$"): bytes_list.append(int(tok.replace("$","0x"), 16))
            elif tok.endswith("h"): bytes_list.append(int(tok[:-1], 16))
            elif tok.isdigit(): bytes_list.append(int(tok))
glyphs = {tuple(bytes_list[(ch-32)*8:(ch-32)*8+8]): chr(ch) for ch in range(32, 127)}
with open("/tmp/final_test.ppm", "rb") as f:
    assert f.readline().strip() == b"P6"
    line = f.readline()
    while line.startswith(b"#"): line = f.readline()
    w, h = map(int, line.split())
    f.readline()
    data = f.read()
for row in range(0, 400, 16):
    chars = []
    for col in range(0, 640, 8):
        pat = [sum((1 << (7-dx)) for dx in range(8) if data[((row+dy*2)*w+col+dx)*3]>64 or data[((row+dy*2)*w+col+dx)*3+1]>64 or data[((row+dy*2)*w+col+dx)*3+2]>64) for dy in range(8)]
        chars.append(glyphs.get(tuple(pat), " " if sum(pat)==0 else "?"))
    s = "".join(chars).rstrip()
    if s: print(f"{row//16:2d}: {s}")