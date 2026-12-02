# Mock of the board API (firmware 1.5.0, docs/API.md) for web/index.html tests: python mock_board.py <web-dir> <port>
# Animals and feeders are separate: up to 4 animals (exist = have a name) with chips, food history per feeder bowl,
# every event carries its animal (`pet`, same rules as main/pets.c pets_meal_pet).
#   OCF_MOCK_CHIPS=1     the feeder reports microchips (one own cat, one visitor), no animal yet
#   GET /__scenario      two feeders, Milow (cat) and Aayla (dog), food change at feeder 1 in the middle of today
#   GET /__board, /__down, /__up   state of the mock / board off / on
import http.server, json, sys, time, os, datetime, zlib
from urllib.parse import parse_qs
WEB, PORT = sys.argv[1], int(sys.argv[2])
now = int(time.time())
STATE0 = {'paired': True, 'online': True, 'decoded': True, 'need_restart': False, 'battery_v': 5.6, 'fw': 406, 'bowls': 2,
          'left_g': 32.0, 'right_g': 18.5, 'target_l': 40, 'target_r': 40, 'lid_open': False,
          'close_delay': 'normal', 'tare_acks': 0, 'version': '1.0.0'}
SETTINGS = {'brightness': 80, 'night_on': False, 'night_from': '22:00', 'night_to': '06:30', 'wet_l': False, 'wet_r': False,
            'sd_archive': False, 'ota_allowed': True, 'kcal_on': False}
STORAGE = {'sd': True, 'sd_total_mb': 7600, 'sd_free_mb': 7480, 'sd_error': '', 'archive_on': False, 'archive_active': False,
           'archived': 0, 'pending': 0, 'flash_records': 120, 'flash_capacity': 32640, 'version': '1.2.0', 'build': 'b1'}
board = {'v': 0, 'log': [], 'down': False, 'pairing': 0, 'forgot': []}
PETS = {}                                   # pet -> {name, species, weight_g, factor_pct, goal_set, jpg, thumb}
FOOD = {d: [[], []] for d in range(4)}      # feeder -> [[left], [right]] of {since, kcal, name}, oldest first
CHIPS = []                                  # [{chip, pet}]
SORTS = []                                  # own food sorts [{name, kcal}] (/api/sorts, at most 16)
DEVS = {0: dict(STATE0)}                    # paired feeders
EVENTS = [{'t': now - 3600 * h, 'dev': 0, 'action': 1, 'secs': 40 + h, 'l_from': 40, 'l_to': 36, 'r_from': 30, 'r_to': 29} for h in range(1, 6)]
if os.environ.get('OCF_MOCK_CHIPS'):
    for i, e in enumerate(EVENTS): e['chip'] = '0a0b0c0d0e9f21' if i == 2 else '0102030405e8c1'
NEW_PET = lambda: {'name': '', 'species': 'cat', 'weight_g': 0, 'factor_pct': 100, 'goal_set': 0, 'jpg': b'', 'thumb': b''}

def today0():
    return int(datetime.datetime.combine(datetime.date.today(), datetime.time()).timestamp())

def scenario_zwei():
    """Two feeders; Milow (cat, chip ...a1a1) eats at feeder 1, Aayla (dog, chip ...b2b2) at feeder 2 and once today at
    feeder 1. Feeder 1 left: 400 kcal/100 g, from 70 % of today on 300 kcal/100 g. 8 complete days before: Milow 2 x 30 g
    a day at feeder 1 (240 kcal, goal 227 -> in range), Aayla 2 x 180 g at feeder 2 (1260 kcal, goal 979 -> more)."""
    global EVENTS
    t = int(time.time()); T0 = today0(); span = max(600, t - T0)
    at = lambda f: T0 + int(span * f)
    PETS.clear(); CHIPS.clear()
    PETS[0] = {**NEW_PET(), 'name': 'Milow', 'species': 'cat', 'weight_g': 4800, 'factor_pct': 100}
    PETS[1] = {**NEW_PET(), 'name': 'Aayla', 'species': 'dog', 'weight_g': 18000, 'factor_pct': 160}
    CHIPS.extend([{'chip': '0000000000a1a1', 'pet': 0}, {'chip': '0000000000b2b2', 'pet': 1}])
    DEVS.clear(); DEVS[0] = dict(STATE0); DEVS[1] = dict(STATE0, left_g=200.0, right_g=0.0, target_l=300, target_r=0)
    for d in range(4): FOOD[d] = [[], []]
    FOOD[0][0] = [{'since': T0 - 30 * 86400, 'kcal': 400, 'name': 'Alt trocken'}, {'since': at(0.7), 'kcal': 300, 'name': 'Neu trocken'}]
    FOOD[1][0] = [{'since': T0 - 30 * 86400, 'kcal': 350, 'name': 'Hund trocken'}]
    def meal(tt, dev, chip, g):
        f = 300 if dev else 50
        return {'t': tt, 'dev': dev, 'action': 1, 'secs': 90, 'l_from': f, 'l_to': f - g, 'r_from': 20, 'r_to': 20, 'chip': chip}
    ev = []
    for d in range(1, 9):   # complete days
        day = T0 - d * 86400
        ev += [meal(day + 8 * 3600, 0, '0000000000a1a1', 30), meal(day + 19 * 3600, 0, '0000000000a1a1', 30),
               meal(day + 7 * 3600, 1, '0000000000b2b2', 180), meal(day + 18 * 3600, 1, '0000000000b2b2', 180)]
    ev.append(meal(T0 - 2 * 86400 + 12 * 3600, 0, '0c0c0c0c0c0c0c', 5))           # a strange cat
    # today: Milow 10 g at 20 %, 40 %, 80 % (food change at 70 %), Aayla 10 g at feeder 1 at 50 %, 100 g at feeder 2 at 60 %
    ev += [meal(at(0.2), 0, '0000000000a1a1', 10), meal(at(0.4), 0, '0000000000a1a1', 10), meal(at(0.8), 0, '0000000000a1a1', 10),
           meal(at(0.5), 0, '0000000000b2b2', 10), meal(at(0.6), 1, '0000000000b2b2', 100)]
    EVENTS = sorted(ev, key=lambda e: -e['t'])
    SETTINGS['kcal_on'] = True

def exists(p): return p in PETS and bool(PETS[p]['name'])
def pet_of(e):   # main/pets.c pets_meal_pet
    if e.get('chip'):
        c = next((c for c in CHIPS if c['chip'] == e['chip']), None)
        if c: return c['pet'] if exists(c['pet']) else -1
        if any(exists(x['pet']) for x in CHIPS): return -1   # a chip is known: an unknown one is strange
    # no chip, or no chip assigned yet: the only animal
    own = [p for p in PETS if exists(p)]
    return own[0] if len(own) == 1 else -1
def eaten10(e):
    l, r = round(max(0, e['l_from'] - e['l_to']) * 10), round(max(0, e['r_from'] - e['r_to']) * 10)
    return (l + r, 0) if e.get('big') else (l, r)
def kcal10_at(dev, bowl, t):   # pets_kcal10_at: before the first entry the first food
    k = 0
    for i, f in enumerate(FOOD[dev][bowl]):
        if i == 0 or f['since'] <= t: k = round(f['kcal'] * 10)
        else: break
    return k
def goal(p):
    x = PETS[p]
    if x['goal_set']: return x['goal_set']
    w = x['weight_g'] / 1000
    return int(70 * w ** 0.75 * x['factor_pct'] / 100 + 0.5) if w and x['factor_pct'] else 0
def summary():   # pets_summary: 14 days, today's figures per animal and feeder
    t = int(time.time()); T0 = today0()
    pets = {p: {'g10': 0, 'meals': 0, 'last_t': 0, 'last_dev': -1, 'kcal10': 0, 'known': True} for p in PETS if exists(p)}
    devs = {d: {'pets': set(), 'kcal10': 0, 'known': True} for d in range(4)}
    for e in sorted(EVENTS, key=lambda e: -e['t']):
        if e['t'] < t - 14 * 86400: break
        l10, r10 = eaten10(e)
        if e['action'] not in (1, 2) or l10 + r10 < 10: continue
        p, d = pet_of(e), e.get('dev', 0)
        if p < 0: continue
        devs[d]['pets'].add(p)
        x = pets[p]
        if not x['last_t']: x['last_t'], x['last_dev'] = e['t'], d
        if e['t'] < T0: continue
        kl, kr = kcal10_at(d, 0, e['t']), kcal10_at(d, 1, e['t'])
        known = not ((l10 and not kl) or (r10 and not kr))
        kc = (l10 * kl + r10 * kr + 500) // 1000
        x['kcal10'] += kc; x['g10'] += l10 + r10; x['meals'] += 1; x['known'] &= known
        devs[d]['kcal10'] += kc; devs[d]['known'] &= known
    return pets, devs
def cat(p):
    x = PETS.get(p) or {**NEW_PET(), 'factor_pct': 0}
    return {'pet': p, 'name': x['name'], 'photo': bool(x['jpg']), 'thumb': bool(x['thumb']), 'v': board['v'], 'jpg_max': 40960,
            'species': x['species'], 'weight_g': x['weight_g'], 'factor_pct': x['factor_pct'], 'goal_set': x['goal_set'],
            'goal': goal(p) if p in PETS else 0, 'chips': [c['chip'] for c in CHIPS if c['pet'] == p]}
def state(dev):
    pets, devs = summary()
    kon = SETTINGS['kcal_on']
    j = {'dev': dev, 'devs': [{'dev': d, 'online': True, 'pets': sorted(devs[d]['pets'])} for d in sorted(DEVS)], 'pets': [], 'kcal_on': kon,
         'pairing': board['pairing'], 'now': int(time.time()),
         'v': zlib.crc32(json.dumps([PETS, CHIPS, FOOD, SORTS], sort_keys=True, default=str).encode())}   # like the board: changes with every change
    for p in sorted(pets):
        x = pets[p]
        o = {'pet': p, 'name': PETS[p]['name'], 'species': PETS[p]['species'], 'photo': bool(PETS[p]['jpg']), 'g_today': x['g10'] / 10,
             'meals_today': x['meals'], 'last_t': x['last_t'], 'last_dev': x['last_dev']}
        if kon: o.update(kcal_today=x['kcal10'] / 10, kcal_known=x['known'], kcal_goal=goal(p))
        j['pets'].append(o)
    if kon: j.update(kcal_today=devs[dev]['kcal10'] / 10, kcal_known=devs[dev]['known'])
    j.update(DEVS.get(dev) or {**STATE0, 'paired': False, 'online': False})
    return j
def food(dev): return {'dev': dev, 'v': board['v'], 'food': FOOD[dev]}
def food_set(dev, b, since, kcal, name):   # pets_set_food: within 10 min = correction, full = the oldest goes
    if not since:   # "from now on": always the newest entry (main/pets.c pets_set_food)
        since = int(time.time())
        if FOOD[dev][b] and since < FOOD[dev][b][-1]['since'] + 600: since = FOOD[dev][b][-1]['since'] + 600
    l = [f for f in FOOD[dev][b] if abs(f['since'] - since) >= 600]
    if len(l) >= 10: l = l[1:]
    l.append({'since': since, 'kcal': round(kcal * 10) / 10, 'name': name})
    FOOD[dev][b] = sorted(l, key=lambda f: f['since'])
def chips_out(): return [{'chip': x['chip'], 'name': PETS[x['pet']]['name'], 'pet': x['pet']} for x in CHIPS]

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, body, ctype='application/json'):
        if isinstance(body, (dict, list)): body = json.dumps(body).encode()
        self.send_response(code); self.send_header('Content-Type', ctype); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def q(self, key, default):
        v = parse_qs((self.path.split('?') + [''])[1]).get(key)
        return int(v[0]) if v else default
    def dev(self): return self.q('dev', min(DEVS) if DEVS else 0)
    def do_GET(self):
        p = self.path.split('?')[0]
        if p == '/__down': board['down'] = True; return self.send(200, {'down': True})
        if p == '/__up': board['down'] = False; return self.send(200, {'down': False})
        if p == '/__scenario': scenario_zwei(); return self.send(200, {'ok': True})
        if board['down'] and p.startswith('/api/'): return self.send(503, b'', 'text/plain')   # board switched off
        if p in ('/', '/index.html'): return self.send(200, open(os.path.join(WEB, 'index.html'), 'rb').read(), 'text/html; charset=utf-8')
        if p == '/api/state': return self.send(200, state(self.dev()))
        if p == '/api/events': return self.send(200, [{**e, 'pet': pet_of(e)} for e in EVENTS])
        if p == '/api/settings': return self.send(200, SETTINGS)
        if p == '/api/cat': return self.send(200, cat(self.q('pet', 0)))
        if p == '/api/food': return self.send(200, food(self.dev()))
        if p == '/api/chips': return self.send(200, chips_out())
        if p == '/api/storage': return self.send(200, {**STORAGE, 'ota_allowed': SETTINGS['ota_allowed'], 'archive_on': SETTINGS['sd_archive']})
        if p == '/api/photo':
            x = PETS.get(self.q('pet', 0))
            return self.send(200, x['jpg'], 'image/jpeg') if x and x['jpg'] else self.send(404, b'kein Foto', 'text/plain')
        if p == '/api/sorts': return self.send(200, {'v': board['v'], 'max': 16, 'sorts': SORTS})
        if p == '/__board':   # pet 0 at the top (older tests), everything else below
            x = PETS.get(0) or NEW_PET()
            return self.send(200, {**cat(0), 'jpg_len': len(x['jpg']), 'thumb_len': len(x['thumb']), 'log': board['log'], 'food': FOOD[0],
                                   'foods': FOOD, 'pets': {k: cat(k) for k in PETS if exists(k)}, 'devs': sorted(DEVS),
                                   'bowls': (DEVS.get(0) or STATE0)['bowls'], 'chips': chips_out(), 'sorts': SORTS, 'settings': SETTINGS, 'build': STORAGE['build']})
        fp = os.path.join(WEB, p.lstrip('/'))
        if os.path.isfile(fp): return self.send(200, open(fp, 'rb').read(), 'application/octet-stream')
        self.send(404, b'', 'text/plain')
    def do_POST(self):
        p, q = (self.path.split('?') + [''])[:2]
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        bad = lambda t=b'Angaben ungueltig': self.send(400, t, 'text/plain')
        if p == '/api/cat':
            j = json.loads(body or b'{}')
            pet = j['pet'] if isinstance(j.get('pet'), int) else self.q('pet', 0)
            if pet == -1:   # new animal in the first free place; without a name: Aayla (dog) / Milow (cat), "Milow 2" if taken
                pet = next((i for i in range(4) if not exists(i)), -2)
                if pet < 0: return bad()
                PETS[pet] = NEW_PET(); board['log'].append('new')
                if not j.get('name'):
                    base = 'Aayla' if j.get('species') == 'dog' else 'Milow'
                    taken = {PETS[k]['name'] for k in PETS if k != pet and exists(k)}
                    j['name'] = next(n for n in [base] + [f'{base} {k}' for k in range(2, 6)] if n not in taken)
            if not 0 <= pet < 4: return bad()
            x = PETS.setdefault(pet, NEW_PET())
            if 'name' in j:
                n = j['name']
                if not n or len(n.encode()) >= 49: return bad(b'Name ungueltig')
                x['name'] = n; board['log'].append('name')
            if 'species' in j:
                if j['species'] not in ('cat', 'dog'): return bad()
                x['species'] = j['species']; board['log'].append('species')
            for k, hi in (('weight_g', 65000), ('factor_pct', 255), ('goal_set', 9000)):
                if k in j:
                    if not (isinstance(j[k], (int, float)) and 0 <= j[k] <= hi): return bad()
                    x[k] = int(j[k]); board['log'].append(k)
            if 'food' in j: return bad()   # 1.4.x had the food on the animal; since 1.5.0 /api/food
            board['v'] += 1; return self.send(200, cat(pet))
        if p == '/api/pet/delete':
            pet = json.loads(body or b'{}').get('pet')
            ok = isinstance(pet, int) and 0 <= pet < 4
            if ok: CHIPS[:] = [c for c in CHIPS if c['pet'] != pet]; PETS.pop(pet, None); board['v'] += 1; board['log'].append('pet_delete')
            return self.send(200, {'ok': ok})
        if p == '/api/food':
            j = json.loads(body or b'{}'); dev = j.get('dev', self.dev()); b = j.get('bowl')
            if b not in (0, 1) or dev not in range(4): return bad(b'Futter ungueltig')
            if 'delete' in j:
                l = FOOD[dev][b]
                if not any(f['since'] == j['delete'] for f in l): return bad(b'Futter ungueltig')
                FOOD[dev][b] = [f for f in l if f['since'] != j['delete']]; board['log'].append('food_delete')
            else:
                k, n = j.get('kcal'), j.get('name')
                if not isinstance(k, (int, float)) or not 0 <= k <= 900 or not isinstance(n, str) or len(n.encode()) >= 40: return bad(b'Futter ungueltig')
                food_set(dev, b, int(j.get('since') or 0), k, n); board['log'].append('food')
            board['v'] += 1; return self.send(200, food(dev))
        if p == '/api/sorts':   # pets_sort_save / pets_sort_delete
            j = json.loads(body or b'{}')
            if 'delete' in j:
                if not any(s['name'] == j['delete'] for s in SORTS): return bad(b'Sorte ungueltig')
                SORTS[:] = [s for s in SORTS if s['name'] != j['delete']]; board['log'].append('sort_delete')
            else:
                k, n = j.get('kcal'), j.get('name')
                if not isinstance(k, (int, float)) or not 0 < k <= 900 or not isinstance(n, str) or not n or len(n.encode()) >= 40: return bad(b'Sorte ungueltig')
                old = next((s for s in SORTS if s['name'] == n), None)
                if old: old['kcal'] = round(k * 10) / 10
                elif len(SORTS) >= 16: return bad(b'Liste voll')
                else: SORTS.append({'name': n, 'kcal': round(k * 10) / 10})
                board['log'].append('sort')
            board['v'] += 1; return self.send(200, {'v': board['v'], 'max': 16, 'sorts': SORTS})
        if p == '/api/photo':
            kind, pet = ('thumb' if 'kind=thumb' in q else 'jpg'), self.q('pet', 0)
            if not exists(pet): return bad(b'kein Tier')
            if kind == 'thumb' and len(body) != 96 * 96 * 2: return bad(b'thumb size')
            if kind == 'jpg' and (len(body) > 104 * 1024 or body[:2] != b'\xff\xd8'): return bad(b'jpg')
            PETS[pet][kind] = body; board['v'] += 1; board['log'].append(kind); return self.send(200, cat(pet))
        if p == '/api/chips':
            j = json.loads(body or b'{}'); c, pet = j.get('chip', ''), j.get('pet')
            if len(c) != 14 or not isinstance(pet, int) or pet >= 4 or (pet >= 0 and not exists(pet)): return bad(b'Chip/Name ungueltig')
            CHIPS[:] = [x for x in CHIPS if x['chip'] != c] + ([{'chip': c, 'pet': pet}] if pet >= 0 else [])
            board['log'].append('chip'); return self.send(200, chips_out())
        if p == '/api/bowls':
            j = json.loads(body or b'{}'); b = j.get('bowls'); dev = j.get('dev', self.dev())
            if b not in (1, 2) or dev not in DEVS: return self.send(200, {'ok': False})
            DEVS[dev]['bowls'] = b; board['log'].append('bowls'); return self.send(200, {'ok': True})
        if p == '/api/update':
            # like the board: refused when switched off, else accepted, "restart" = new build id
            if not SETTINGS['ota_allowed']: return self.send(200, {'ok': False, 'error': 'Updates ueber WLAN sind ausgeschaltet'})
            if len(body) < 1024 or body[0] != 0xE9: return self.send(200, {'ok': False, 'error': 'keine Firmware-Datei'})
            STORAGE['build'] = 'b2'; STORAGE['version'] = '1.2.1'; board['log'].append('update'); return self.send(200, {'ok': True, 'error': ''})
        if p == '/api/settings': SETTINGS.update(json.loads(body or b'{}')); return self.send(200, SETTINGS)
        if p == '/api/pair': board['pairing'] = 120; board['log'].append('pair'); return self.send(200, {'ok': True, 'pairing': 120})
        if p == '/api/forget':   # unpair: its food goes, animals and history stay
            d = json.loads(body or b'{}').get('dev')
            board['forgot'].append(d); DEVS.pop(d, None)
            if d in FOOD: FOOD[d] = [[], []]
            board['log'].append('forget'); return self.send(200, {'ok': True})
        if p == '/api/target':
            j = json.loads(body or b'{}'); dev = j.get('dev', self.dev())
            if not (0 <= j.get('grams', -1) <= 500) or dev not in DEVS: return self.send(200, {'ok': False})
            DEVS[dev]['target_r' if j.get('bowl') else 'target_l'] = j['grams']; return self.send(200, {'ok': True})
        self.send(404, b'', 'text/plain')
    def do_DELETE(self):
        if self.path.split('?')[0] == '/api/photo':
            x = PETS.get(self.q('pet', 0))
            if x: x['jpg'] = x['thumb'] = b''
            board['v'] += 1; board['log'].append('delete'); return self.send(200, cat(self.q('pet', 0)))
        self.send(404, b'', 'text/plain')
http.server.ThreadingHTTPServer(('127.0.0.1', PORT), H).serve_forever()
