#!/usr/bin/env python3
"""從 src/*.h 收集遊戲用到的字，產生手機版內建的小字型（Noto Sans CJK TC Bold 子集，SIL OFL 1.1）。
用法：python3 tools/make_font.py /path/to/NotoSansCJK-Bold.ttc"""
import sys, glob, subprocess, os
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
chars = set(chr(c) for c in range(0x20, 0x7f))
chars |= set("０１２３４５６７８９％＋－：；，。！？「」（）／・…★　")
for f in glob.glob(os.path.join(root, 'src', '*.h')):
    for ch in open(f, encoding='utf-8').read():
        if ord(ch) > 0x7f: chars.add(ch)
# 玩家可以自己取名字：加上常用字（Big5 常用字 5401 字＋GB2312 一級字 3755 字），排行榜上別人的名字才顯示得出來
for hi in range(0xA4, 0xC7):
    for lo in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
        try: chars.add(bytes([hi, lo]).decode('big5'))
        except UnicodeDecodeError: pass
for hi in range(0xB0, 0xD8):
    for lo in range(0xA1, 0xFF):
        try: chars.add(bytes([hi, lo]).decode('gb2312'))
        except UnicodeDecodeError: pass
text = ''.join(sorted(chars))
src = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'
out = os.path.join(root, 'src', 'android', 'assets', 'font.otf')
subprocess.check_call(['pyftsubset', src, '--font-number=3', '--text=' + text, '--output-file=' + out,
                       '--layout-features=', '--no-hinting', '--desubroutinize', '--name-IDs=*'])
print(len(chars), 'chars ->', out, os.path.getsize(out), 'bytes')
