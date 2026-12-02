# Mock of the board API for web/index.html tests: python mock_board.py <web-dir> <port>
import http.server, json, sys, time, os
WEB, PORT = sys.argv[1], int(sys.argv[2])
board = {'name': '', 'jpg': b'', 'thumb': b'', 'v': 0, 'log': [], 'down': False,
         'species': 'cat', 'weight_g': 0, 'factor_pct': 100, 'goal_set': 0, 'food': [[], []], 'pairing': 0, 'forgot': []}
now = int(time.time())
STATE = {'paired': True, 'online': True, 'decoded': True, 'battery_v': 5.6, 'fw': 406, 'bowls': 2,
         'left_g': 32.0, 'right_g': 18.5, 'target_l': 40, 'target_r': 40, 'lid_open': False,
         'close_delay': 'normal', 'tare_acks': 0, 'now': now, 'version': '1.0.0'}
EVENTS = [{'t': now - 3600 * h, 'action': 1, 'secs': 40 + h, 'l_from': 40, 'l_to': 36, 'r_from': 30, 'r_to': 29} for h in range(1, 6)]
# OCF_MOCK_CHIPS=1: the feeder reports microchips (one own cat, one visitor) - like the board since 2026-11-23
if os.environ.get('OCF_MOCK_CHIPS'):
    for i, e in enumerate(EVENTS): e['chip'] = '0a0b0c0d0e9f21' if i == 2 else '0102030405e8c1'
SETTINGS = {'brightness': 80, 'night_on': False, 'night_from': '22:00', 'night_to': '06:30', 'wet_l': False, 'wet_r': False,
            'sd_archive': False, 'ota_allowed': True}
CHIPS = []
STORAGE = {'sd': True, 'sd_total_mb': 7600, 'sd_free_mb': 7480, 'sd_error': '', 'archive_on': False, 'archive_active': False,
           'archived': 0, 'pending': 0, 'flash_records': 120, 'flash_capacity': 32640, 'version': '1.2.0', 'build': 'b1'}
def goal():
    if board['goal_set']: return board['goal_set']
    w = board['weight_g'] / 1000
    return round(70 * w ** 0.75 * board['factor_pct'] / 100) if w else 0
def cat(): return {'dev': 0, 'name': board['name'], 'photo': bool(board['jpg']), 'thumb': bool(board['thumb']), 'v': board['v'], 'jpg_max': 40960,
                   'species': board['species'], 'weight_g': board['weight_g'], 'factor_pct': board['factor_pct'], 'goal_set': board['goal_set'],
                   'goal': goal(), 'food': board['food']}
def state(): return {**STATE, 'dev': 0, 'pairing': board['pairing'], 'kcal_goal': goal(),
                     'devs': [] if 0 in board['forgot'] else [{'dev': 0, 'name': board['name'], 'species': board['species'], 'online': True}]}
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, body, ctype='application/json'):
        if isinstance(body, (dict, list)): body = json.dumps(body).encode()
        self.send_response(code); self.send_header('Content-Type', ctype); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        p = self.path.split('?')[0]
        if p == '/__down': board['down'] = True; return self.send(200, {'down': True})
        if p == '/__up': board['down'] = False; return self.send(200, {'down': False})
        if board['down'] and p.startswith('/api/'): return self.send(503, b'', 'text/plain')   # board switched off
        if p in ('/', '/index.html'): return self.send(200, open(os.path.join(WEB, 'index.html'), 'rb').read(), 'text/html; charset=utf-8')
        if p == '/api/state': return self.send(200, state())
        if p == '/api/events': return self.send(200, EVENTS)
        if p == '/api/settings': return self.send(200, SETTINGS)
        if p == '/api/cat': return self.send(200, cat())
        if p == '/api/chips': return self.send(200, CHIPS)
        if p == '/api/storage': return self.send(200, {**STORAGE, 'ota_allowed': SETTINGS['ota_allowed'], 'archive_on': SETTINGS['sd_archive']})
        if p == '/api/photo': return self.send(200, board['jpg'], 'image/jpeg') if board['jpg'] else self.send(404, b'kein Foto', 'text/plain')
        if p == '/futter.json': return self.send(200, open(os.path.join(WEB, 'futter.json'), 'rb').read())
        if p == '/__board': return self.send(200, {**cat(), 'jpg_len': len(board['jpg']), 'thumb_len': len(board['thumb']), 'log': board['log'],
                                                  'bowls': STATE['bowls'], 'chips': CHIPS, 'settings': SETTINGS, 'build': STORAGE['build']})
        fp = os.path.join(WEB, p.lstrip('/'))
        if os.path.isfile(fp): return self.send(200, open(fp, 'rb').read(), 'application/octet-stream')
        self.send(404, b'', 'text/plain')
    def do_POST(self):
        p, q = (self.path.split('?') + [''])[:2]
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        if p == '/api/cat':
            j = json.loads(body or b'{}')
            if 'name' in j:
                n = j['name']
                if not n or len(n.encode()) >= 49: return self.send(400, b'Name ungueltig', 'text/plain')
                board['name'] = n; board['log'].append('name')
            if 'species' in j:
                if j['species'] not in ('cat', 'dog'): return self.send(400, b'Angaben ungueltig', 'text/plain')
                board['species'] = j['species']; board['log'].append('species')
            for k, hi in (('weight_g', 65000), ('factor_pct', 250), ('goal_set', 9000)):
                if k in j:
                    if not (isinstance(j[k], (int, float)) and 0 <= j[k] <= hi): return self.send(400, b'Angaben ungueltig', 'text/plain')
                    board[k] = int(j[k]); board['log'].append(k)
            if 'food' in j:
                f = j['food']
                if f.get('bowl') not in (0, 1) or not (0 <= f.get('kcal', -1) <= 900) or not f.get('name'): return self.send(400, b'Angaben ungueltig', 'text/plain')
                board['food'][f['bowl']].append({'since': int(time.time()), 'kcal': f['kcal'], 'name': f['name']}); board['log'].append('food')
            board['v'] += 1; return self.send(200, cat())
        if p == '/api/photo':
            kind = 'thumb' if 'kind=thumb' in q else 'jpg'
            if kind == 'thumb' and len(body) != 96 * 96 * 2: return self.send(400, b'thumb size', 'text/plain')
            if kind == 'jpg' and (len(body) > 104 * 1024 or body[:2] != b'\xff\xd8'): return self.send(400, b'jpg', 'text/plain')
            board[kind] = body; board['v'] += 1; board['log'].append(kind); return self.send(200, cat())
        if p == '/api/chips':
            j = json.loads(body or b'{}'); c, n = j.get('chip', ''), j.get('name')
            if len(c) != 14 or not isinstance(n, str) or len(n.encode()) > 24: return self.send(400, b'Chip/Name ungueltig', 'text/plain')
            CHIPS[:] = [x for x in CHIPS if x['chip'] != c] + ([{'chip': c, 'name': n}] if n else [])
            board['log'].append('chip'); return self.send(200, CHIPS)
        if p == '/api/bowls':
            b = json.loads(body or b'{}').get('bowls')
            if b not in (1, 2): return self.send(200, {'ok': False})
            STATE['bowls'] = b; board['log'].append('bowls'); return self.send(200, {'ok': True})
        if p == '/api/update':
            # like the board: refused when switched off, else accepted, "restart" = new build id
            if not SETTINGS['ota_allowed']: return self.send(200, {'ok': False, 'error': 'Updates ueber WLAN sind ausgeschaltet'})
            if len(body) < 1024 or body[0] != 0xE9: return self.send(200, {'ok': False, 'error': 'keine Firmware-Datei'})
            STORAGE['build'] = 'b2'; STORAGE['version'] = '1.2.1'; board['log'].append('update'); return self.send(200, {'ok': True, 'error': ''})
        if p == '/api/settings': SETTINGS.update(json.loads(body or b'{}')); return self.send(200, SETTINGS)
        if p == '/api/pair': board['pairing'] = 120; board['log'].append('pair'); return self.send(200, {'ok': True, 'pairing': 120})
        if p == '/api/forget': board['forgot'].append(json.loads(body or b'{}').get('dev')); board['log'].append('forget'); return self.send(200, {'ok': True})
        if p == '/api/target':
            j = json.loads(body or b'{}')
            if not (0 <= j.get('grams', -1) <= 500): return self.send(200, {'ok': False})
            STATE['target_r' if j.get('bowl') else 'target_l'] = j['grams']; return self.send(200, {'ok': True})
        self.send(404, b'', 'text/plain')
    def do_DELETE(self):
        if self.path.split('?')[0] == '/api/photo':
            board['jpg'] = board['thumb'] = b''; board['v'] += 1; board['log'].append('delete'); return self.send(200, cat())
        self.send(404, b'', 'text/plain')
http.server.ThreadingHTTPServer(('127.0.0.1', PORT), H).serve_forever()
