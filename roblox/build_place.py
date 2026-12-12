"""不用 Rojo 也能產生 Roblox Studio 可以打開的 .rbxlx（2D 像素版：畫面在遊戲裡用 EditableImage 畫）。
用法：python3 build_place.py [輸出檔]"""
import sys, os, json
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
tree = json.load(open(os.path.join(HERE, 'default.project.json'), encoding='utf-8'))['tree']
ref = [0]

def item(cls, name, children='', source=None, extra=None):
    ref[0] += 1
    props = f'<string name="Name">{escape(name)}</string>'
    for k, v in (extra or {}).items():
        if isinstance(v, bool): props += f'<bool name="{k}">{"true" if v else "false"}</bool>'
    if source is not None:
        assert ']]>' not in source
        props += f'<ProtectedString name="Source"><![CDATA[{source}]]></ProtectedString>'
    return f'<Item class="{cls}" referent="RBX{ref[0]:08X}"><Properties>{props}</Properties>{children}</Item>'

def node(name, spec, service=False):
    if '$path' in spec:
        path = spec['$path']
        src = open(os.path.join(HERE, path), encoding='utf-8').read()
        cls = 'Script' if path.endswith('.server.luau') else 'LocalScript' if path.endswith('.client.luau') else 'ModuleScript'
        return item(cls, name, source=src)
    kids = ''.join(node(k, v) for k, v in spec.items() if not k.startswith('$'))
    cls = spec.get('$className', name)
    return item(cls, name, kids, extra=spec.get('$properties'))

body = ''.join(node(k, v, True) for k, v in tree.items() if not k.startswith('$'))
xml = ('<roblox xmlns:xmime="http://www.w3.org/2005/05/xmlmime" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
       'xsi:noNamespaceSchemaLocation="http://www.roblox.com/roblox.xsd" version="4">' + body + '</roblox>')
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'BeachTrash.rbxlx')
open(out, 'w', encoding='utf-8').write(xml)
print('wrote', out, len(xml), 'bytes')
