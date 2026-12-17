"""產生三個 .rbxmx 模型（在已發佈的 Roblox 場景裡用「從檔案插入」直接換掉程式）。
用法：python3 build_models.py 輸出資料夾"""
import sys, os, json
sys.argv = [sys.argv[0], os.devnull] + sys.argv[1:]
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'build_place.py'), encoding='utf-8').read().split('body = ')[0])
outdir = sys.argv[2]
HEAD = ('<roblox xmlns:xmime="http://www.w3.org/2005/05/xmlmime" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
        'xsi:noNamespaceSchemaLocation="http://www.roblox.com/roblox.xsd" version="4">')
for fname, spec_path in [('BeachTrash.rbxmx', ['ReplicatedStorage', 'BeachTrash']),
                         ('BeachTrashServer.rbxmx', ['ServerScriptService', 'BeachTrashServer']),
                         ('BeachTrashClient.rbxmx', ['StarterPlayer', 'StarterPlayerScripts', 'BeachTrashClient'])]:
    spec = tree
    for k in spec_path: spec = spec[k]
    xml = HEAD + node(spec_path[-1], spec) + '</roblox>'
    open(os.path.join(outdir, fname), 'w', encoding='utf-8').write(xml)
    print('wrote', fname, len(xml))
