#!/usr/bin/env python3
"""把網頁版需要的遊戲檔案打包：beachtrash.wasm、字型、遊戲截圖、像素圖示 → build/web-assets.tar.gz
用法：python3 tools/web_assets.py <wasm資料夾> <截圖資料夾(桌面)> <截圖資料夾(手機)> <精靈資料夾>"""
import os, sys, tarfile, shutil
from PIL import Image
wasm_dir, shots_d, shots_m, spr_dir = sys.argv[1:5]
out = 'build/web-assets'
shutil.rmtree(out, ignore_errors=True)
for d in ('demo', 'assets/img', 'assets/shots'): os.makedirs(os.path.join(out, d), exist_ok=True)
shutil.copy(os.path.join(wasm_dir, 'beachtrash.wasm'), os.path.join(out, 'demo'))
shutil.copy(os.path.join(wasm_dir, 'font.otf'), os.path.join(out, 'demo'))
for f in os.listdir(spr_dir):
    if not f.endswith('.ppm'): continue
    im = Image.open(os.path.join(spr_dir, f)).convert('RGBA'); px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            if px[x, y][:3] == (255, 0, 255): px[x, y] = (0, 0, 0, 0)
    im.resize((im.width * 8, im.height * 8), Image.NEAREST).save(os.path.join(out, 'assets/img', f[:-4] + '.png'), optimize=True)
pick = {'02_title': 'title', '04_casual': 'casual', '04b_storm_drift': 'storm', '08_shop': 'shop', '12_timeattack': 'timeattack',
        '07_book': 'book', '11_night': 'night', '06_quests': 'quests', '09c_sync_linked': 'sync',
        '21_sort': 'sort', '22_casual_events': 'events', '23_shop_skins': 'skins', '26_wheel': 'wheel',
        '31_xmas_casual': 'xmas', '35_facts': 'facts'}
for k, v in pick.items():
    Image.open(os.path.join(shots_d, k + '.ppm')).convert('RGB').save(os.path.join(out, 'assets/shots', v + '.webp'), lossless=True, method=6)
Image.open(os.path.join(shots_m, '03_casual_nobag.ppm')).convert('RGB').save(os.path.join(out, 'assets/shots/mobile.webp'), lossless=True, method=6)
icon = Image.open('src/android/res/mipmap-xxxhdpi/ic_launcher.png')
icon.save(os.path.join(out, 'assets/img/icon.png')); icon.resize((64, 64), Image.NEAREST).save(os.path.join(out, 'favicon.png'))
with tarfile.open('build/web-assets.tar.gz', 'w:gz') as t:
    for name in os.listdir(out): t.add(os.path.join(out, name), arcname=name)
print('OK build/web-assets.tar.gz', os.path.getsize('build/web-assets.tar.gz'))
