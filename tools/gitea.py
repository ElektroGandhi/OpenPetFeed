"""Gitea-Helfer (PR, Release). Server und Repo aus GITEA_URL / GITEA_REPO, Zugang aus ~/.git-credentials - wird nie ausgegeben.
  python3 gitea.py check
  python3 gitea.py pr <head-zweig> <titel> <body.md>        PR nach main + Merge fast-forward-only
  python3 gitea.py release <tag> <titel> <notes.md> <datei> ...
"""
import os, sys, json, base64, uuid, hashlib, urllib.request, urllib.parse

REPO = os.environ['GITEA_REPO']                      # z. B. benutzer/OpenCatFeed
HOST = os.environ['GITEA_URL'].rstrip('/')           # z. B. https://git.example.org
BASE = HOST + '/api/v1'
line = next(l.strip() for l in open(os.path.expanduser('~/.git-credentials')) if '@' + HOST.split('//', 1)[1] in l)
u = urllib.parse.urlsplit(line)
AUTH = 'Basic ' + base64.b64encode(f'{urllib.parse.unquote(u.username or "")}:{urllib.parse.unquote(u.password or "")}'.encode()).decode()


def api(path, method='GET', data=None, raw=None, ctype='application/json'):
    body = raw if raw is not None else (json.dumps(data).encode() if data is not None else None)
    req = urllib.request.Request(BASE + path, method=method, data=body, headers={'Authorization': AUTH, 'Content-Type': ctype})
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            t = r.read()
            return r.status, (json.loads(t) if t else None)
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode('utf-8', 'replace')[:300]


cmd = sys.argv[1]
if cmd == 'check':
    st, b = api(f'/repos/{REPO}/branches/main')
    print('main:', b['commit']['id'][:10] if st == 200 else st)
    st, rel = api(f'/repos/{REPO}/releases')
    print('Releases:', [x['tag_name'] for x in rel] if st == 200 else st)
elif cmd == 'pr':
    head, title, body = sys.argv[2], sys.argv[3], open(sys.argv[4]).read()
    st, pr = api(f'/repos/{REPO}/pulls', 'POST', {'title': title, 'head': head, 'base': 'main', 'body': body})
    print('PR:', st, pr.get('number') if isinstance(pr, dict) else pr)
    st, r = api(f"/repos/{REPO}/pulls/{pr['number']}/merge", 'POST', {'Do': 'fast-forward-only', 'delete_branch_after_merge': True})
    print('Merge fast-forward-only:', st, '' if st < 300 else r)
    st, b = api(f'/repos/{REPO}/branches/main')
    print('main jetzt:', b['commit']['id'][:10])
elif cmd == 'release':
    tag, title, notes = sys.argv[2:5]
    files = sys.argv[5:]
    body = open(notes).read()
    st, rel = api(f'/repos/{REPO}/releases/tags/{tag}')
    if st == 200:
        st, rel = api(f"/repos/{REPO}/releases/{rel['id']}", 'PATCH', {'name': title, 'body': body, 'draft': False, 'prerelease': False})
    else:
        st, rel = api(f'/repos/{REPO}/releases', 'POST', {'tag_name': tag, 'name': title, 'body': body, 'draft': False, 'prerelease': False})
    print('Release:', st)
    have = {a['name']: a['id'] for a in rel.get('assets', [])}
    for f in files:
        name = os.path.basename(f)
        if name in have:
            api(f"/repos/{REPO}/releases/{rel['id']}/assets/{have[name]}", 'DELETE')
        b = uuid.uuid4().hex
        data = (f'--{b}\r\nContent-Disposition: form-data; name="attachment"; filename="{name}"\r\n'
                'Content-Type: application/octet-stream\r\n\r\n').encode() + open(f, 'rb').read() + f'\r\n--{b}--\r\n'.encode()
        st, r = api(f"/repos/{REPO}/releases/{rel['id']}/assets?name={urllib.parse.quote(name)}", 'POST', raw=data,
                    ctype=f'multipart/form-data; boundary={b}')
        # Gegenprobe: Anhang herunterladen und mit der lokalen Datei vergleichen
        link = urllib.parse.urlsplit(r['browser_download_url'])
        with urllib.request.urlopen(urllib.request.Request(HOST + link.path, headers={'Authorization': AUTH}), timeout=300) as d:
            same = hashlib.sha256(d.read()).digest() == hashlib.sha256(open(f, 'rb').read()).digest()
        print(' ', name, st, 'gleich' if same else 'VERSCHIEDEN')
