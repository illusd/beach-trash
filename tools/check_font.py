#!/usr/bin/env python3
"""檢查手機版字型有沒有包含遊戲裡用到的每個字（缺字就失敗，請執行 tools/make_font.py）。"""
import glob, os, sys
from fontTools.ttLib import TTFont
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cmap = TTFont(os.path.join(root, 'src', 'android', 'assets', 'font.otf')).getBestCmap()
need = set()
for f in glob.glob(os.path.join(root, 'src', '*.h')):
    need |= {ch for ch in open(f, encoding='utf-8').read() if ord(ch) > 0x7f}
missing = sorted(ch for ch in need if ord(ch) not in cmap and ch not in '　')
if missing:
    print('字型缺字：', ''.join(missing)); sys.exit(1)
print('字型 OK，共', len(need), '個非 ASCII 字')
