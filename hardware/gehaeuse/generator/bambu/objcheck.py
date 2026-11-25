import re, sys, collections, zipfile
g, p3 = sys.argv[1], sys.argv[2]
ms = zipfile.ZipFile(p3).read('Metadata/model_settings.config').decode()
ids = {}
for m in re.finditer(r'<object id="(\d+)">\s*<metadata key="name" value="([^"]+)"', ms): ids[m.group(1)] = m.group(2)
inst = dict(re.findall(r'<metadata key="object_id" value="(\d+)"/>\s*<metadata key="instance_id" value="\d+"/>\s*<metadata key="identify_id" value="(\d+)"/>', ms))
name_by_label = {v: ids[k] for k, v in inst.items()}
tool = 0; obj = None; cnt = collections.defaultdict(collections.Counter)
rt = re.compile(r'^M620 S(\d+)A'); ro = re.compile(r'; start printing object, unique label id: (\d+)')
for line in open(g):
    m = rt.match(line)
    if m and int(m.group(1)) < 5: tool = int(m.group(1)); continue
    m = ro.match(line)
    if m: obj = m.group(1); continue
    if line.startswith('; stop printing object'): obj = None; continue
    if obj and line.startswith('G1 ') and ' E' in line and ' E-' not in line: cnt[obj][tool + 1] += 1
NAMES = {1: sys.argv[3]} if len(sys.argv) > 3 else {1: 'braun', 2: 'schwarz', 3: 'weiss', 4: 'beige'}
for o, c in cnt.items():
    print(f'  {name_by_label.get(o, o):24s}', ', '.join(f'{NAMES.get(k, k)} {v}' for k, v in sorted(c.items())))
