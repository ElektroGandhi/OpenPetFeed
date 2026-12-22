# Mock of the board API (firmware 1.7.0, docs/API.md) for web/index.html tests: python mock_board.py <web-dir> <port>
# Animals and feeders are separate: up to 4 animals (exist = have a name) with chips, food history per feeder bowl,
# every event carries its animal (`pet`, same rules as main/pets.c pets_meal_pet).
#   OCF_MOCK_CHIPS=1     the feeder reports microchips (one own cat, one visitor), no animal yet
#   GET /__scenario      two feeders, Milow (cat) and Aayla (dog), food change at feeder 1 in the middle of today
#   GET /__board, /__down, /__up   state of the mock / board off / on
import hashlib, http.server, json, sys, time, os, datetime, zlib
from urllib.parse import parse_qs
import mock_weight as MW   # which weights count (firmware 1.14.0)
WEB, PORT = sys.argv[1], int(sys.argv[2])
now = int(time.time())
STATE0 = {'paired': True, 'online': True, 'decoded': True, 'need_restart': False, 'battery_v': 5.6, 'fw': 406, 'bowls': 2,
          'left_g': 32.0, 'right_g': 18.5, 'target_l': 40, 'target_r': 40, 'lid_open': False,
          'close_delay': 'normal', 'tare_acks': 0, 'version': '1.0.0'}
SETTINGS = {'display_flip': False, 'brightness': 80, 'night_on': False, 'night_from': '22:00', 'night_to': '06:30', 'wet_l': False, 'wet_r': False,
            'sd_archive': False, 'ota_allowed': True, 'kcal_on': False, 'med_on': False, 'app_on': True,
            'lang': 'de'}   # since 1.13: 'de' or 'en' (the real board restarts after a change; the mock does not)
STORAGE = {'sd': True, 'sd_total_mb': 7600, 'sd_free_mb': 7480, 'sd_error': '', 'archive_on': False, 'archive_active': False,
           'archived': 0, 'pending': 0, 'flash_records': 120, 'flash_capacity': 32640, 'version': '1.2.0', 'build': 'b1'}
HITS = {'index': 0}
APP = {'n': ''}                             # /__app?n=2: new firmware with another app
def app_html():   # like tools/web_pack.py: the app knows its own tag
    html = open(os.path.join(WEB, 'index.html'), 'rb').read()
    tag = hashlib.sha256(html + str(APP['n']).encode()).hexdigest()[:8]
    return tag, html.replace(b'@APP@', tag.encode())
board = {'v': 0, 'log': [], 'down': False, 'pairing': 0, 'forgot': []}
PETS = {}                                   # pet -> {name, species, weight_g, factor_pct, goal_set, jpg, thumb}
FOOD = {d: [[], []] for d in range(4)}      # feeder -> [[left], [right]] of {since, kcal, name}, oldest first
CHIPS = []                                  # [{chip, pet}]
SORTS = []                                  # own food sorts [{id, name, kcal, p, f, fi, a, m, add}] (/api/sorts, at most 16)
HEALTH = {}                                 # pet -> {extras, meds, litter: {day: {...}}, given}
DIARY = []                                  # [{id, t, pet, kind, cat, text, dose, photo}] (SD card), newest last
PHOTOS = {}                                 # diary id -> JPEG bytes
CARD = {'in': True}                         # /__nocard removes the SD card
COMP = ('p', 'f', 'fi', 'a', 'm')
def hl(pet): return HEALTH.setdefault(pet, {'extras': [], 'meds': [], 'litter': {}, 'given': 0})
def day_of(t): return datetime.date.fromtimestamp(t).isoformat()
def litter_out(pet):
    return {'pet': pet, 'v': board['v'], 'check': MW.CHECK['on'], 'days': MW.days_out(hl(pet)['litter'])}
def med_state(pet):   # health_med_next (simplified like the board: daily plans, due within 12 h after a planned time)
    now, h = time.time(), hl(pet); nxt, due = 0, False
    for m in h['meds']:
        if not m.get('active') or m.get('on_demand'): continue   # on demand: never due
        for back in range(0, 3):
            d = datetime.date.today() - datetime.timedelta(days=back - 1)
            for tm in m['times']:
                hh, mm = map(int, tm.split(':'))
                t = datetime.datetime.combine(d, datetime.time(hh, mm)).timestamp()
                if t > now and (not nxt or t < nxt): nxt = int(t)
                if now - 12 * 3600 <= t <= now and h['given'] < t - 3600: due = True   # HEALTH_MED_EARLY: 1 h before counts
    return {'pet': pet, 'v': board['v'], 'med_on': SETTINGS['med_on'], 'next': nxt, 'due': due, 'last': h['given'], 'meds': [{**m, 'end': m.get('end') or None} for m in h['meds']]}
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
    FILL.clear()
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
FILL = {}   # dev -> {'on', 'can_g'} (nvs2 "fl<dev>", firmware 1.10.0)
TOKEN = {'t': ''}        # access token (firmware 1.12.0), '' = off
LEARN = {'until': 0.0}   # chip learning window (firmware 1.12.0)
def fill_out(dev):   # fill_plan() + /api/fill: one can wet, the rest of the goal dry (kcal_fill_split)
    c = FILL.get(dev, {'on': False, 'can_g': 70})
    r = {'dev': dev, 'on': c['on'], 'can_g': c['can_g'], 'ok': False, 'pet': -1, 'wet_bowl': -1, 'goal': 0}
    pets_s, devs = summary(); ps = sorted(devs[dev]['pets']) if dev in devs else []
    why = None
    if dev not in DEVS: why = 'Napf nicht gekoppelt'
    elif DEVS[dev]['bowls'] == 1: why = 'nur mit zwei Schalen (Nass und Trocken)'
    elif SETTINGS['wet_l'] == SETTINGS['wet_r']: why = 'eine Schale als Nassfutter markieren, die andere als Trocken'
    elif not ps: why = 'noch kein Tier an diesem Napf gesehen'
    elif len(ps) > 1: why = 'mehrere Tiere fressen hier'
    if why: return {**r, 'why': why}
    r['wet_bowl'] = 0 if SETTINGS['wet_l'] else 1; r['pet'] = ps[0]; r['goal'] = goal(ps[0])
    if not r['goal']: return {**r, 'why': 'kein Tagesziel (Gewicht eintragen)'}
    t = time.time(); kw, kd = kcal10_at(dev, r['wet_bowl'], t), kcal10_at(dev, 1 - r['wet_bowl'], t)
    if not kw or not kd: return {**r, 'why': 'Futter beider Schalen eintragen (kcal)'}
    wk = (c['can_g'] * kw + 500) // 1000; dg = min(500, (max(0, r['goal'] - wk) * 1000 + kd // 2) // kd)
    eaten10 = pets_s[ps[0]]['kcal10']; wl10 = max(0, c['can_g'] * 10 - max(0, devs[dev]['bowl10'][r['wet_bowl']])); wn = (wl10 + 5) // 10   # kcal_fill_now
    rest10 = r['goal'] * 10 - max(0, eaten10) - (wn * kw + 50) // 100; dn = min(500, (rest10 * 100 + kd // 2) // kd) if rest10 > 0 else 0
    if c['on']:   # fill_tick: the targets for now go to the feeder
        DEVS[dev]['target_l' if r['wet_bowl'] == 0 else 'target_r'] = wn; DEVS[dev]['target_r' if r['wet_bowl'] == 0 else 'target_l'] = dn
    return {**r, 'ok': True, 'wet_g': c['can_g'], 'wet_kcal': wk, 'dry_g': dg, 'dry_kcal': (dg * kd + 500) // 1000, 'wet_now': wn, 'dry_now': dn, 'eaten_kcal': (eaten10 + 5) // 10}
def kgoal(wg, f):
    return int(70 * (wg / 1000) ** 0.75 * f / 100 + 0.5) if wg and f else 0
def prof(x):   # main/kcal.c: ideal weight, factor, goal from the profile details (firmware 1.8.0)
    d = x.get('det') or {}
    age = -1
    if d.get('birth'):
        y, m = map(int, d['birth'].split('-')); t = datetime.date.today(); age = (t.year * 12 + t.month - 1) - (y * 12 + m - 1)
    dog, w = x['species'] == 'dog', x['weight_g']
    rib, leg = d.get('rib_mm', 0), d.get('leg_mm', 0)
    f10 = -1
    if not dog and rib and leg:
        bf = ((rib / 10 / 0.7062) - leg / 10) / 0.9156 - leg / 10
        f10 = -1 if bf < 3 or bf > 70 else int(bf * 10 + 0.5)
    ideal = w
    if f10 >= 0: ideal = w * (1000 - f10) / 800
    elif d.get('bcs'): ideal = w * 100 / (100 + (d['bcs'] - 5) * 10)
    ideal = min(65000, int(ideal + 0.5)) if w else 0
    neu = {True: 1, False: 0}.get(d.get('neutered'), 2); act = {'traege': 0, 'normal': 1, 'aktiv': 2}[d.get('activity', 'normal')]
    if 0 <= age < 12: f = 250
    else:
        f = (180 if neu == 0 else 160) if dog else (140 if neu == 0 else 120)
        if age >= (96 if dog else 132): f -= 20 if dog else 10
        f += -20 if act == 0 else (40 if dog else 20) if act == 2 else 0
        if not dog and d.get('outdoor'): f += 10
        if ideal and ideal * 100 < w * 95: f = 100 if dog else 80
    f = max(80, min(250, f))
    return {'ideal_g': ideal, 'fat_pct': f10 / 10 if f10 >= 0 else None, 'factor_auto': f, 'goal_auto': kgoal(ideal, f), 'age_m': age if age >= 0 else None}
def goal(p):
    x = PETS[p]
    if x['goal_set']: return x['goal_set']
    return prof(x)['goal_auto'] if x.get('det') else kgoal(x['weight_g'], x['factor_pct'])
def summary():   # pets_summary: 14 days, today's figures per animal and feeder
    t = int(time.time()); T0 = today0()
    pets = {p: {'g10': 0, 'meals': 0, 'last_t': 0, 'last_dev': -1, 'kcal10': 0, 'known': True} for p in PETS if exists(p)}
    devs = {d: {'pets': set(), 'kcal10': 0, 'known': True, 'bowl10': [0, 0]} for d in range(4)}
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
        devs[d]['kcal10'] += kc; devs[d]['known'] &= known; devs[d]['bowl10'][0] += l10; devs[d]['bowl10'][1] += r10
    return pets, devs
def cat(p):
    x = PETS.get(p) or {**NEW_PET(), 'factor_pct': 0}
    return {'pet': p, 'name': x['name'], 'photo': bool(x['jpg']), 'photo_v': zlib.crc32(x['jpg']) if x['jpg'] else 0, 'thumb': bool(x['thumb']), 'v': board['v'], 'jpg_max': 40960,
            'species': x['species'], 'weight_g': x['weight_g'], 'factor_pct': x['factor_pct'], 'goal_set': x['goal_set'],
            'goal': goal(p) if p in PETS else 0, 'chips': [c['chip'] for c in CHIPS if c['pet'] == p],
            **details_out(x)}
def details_out(x):
    d = x.get('det') or {}
    return {'details': bool(d), 'sex': d.get('sex'), 'neutered': d.get('neutered'), 'birth': d.get('birth'), 'activity': d.get('activity', 'normal'),
            'outdoor': bool(d.get('outdoor')), 'bcs': d.get('bcs'), 'conditions': d.get('conditions', ''), 'weight_auto': d.get('weight_auto', True), 'rib_mm': d.get('rib_mm', 0), 'leg_mm': d.get('leg_mm', 0), **prof(x)}
def state(dev):
    pets, devs = summary()
    kon = SETTINGS['kcal_on']
    j = {'dev': dev, 'devs': [{'dev': d, 'online': True, 'pets': sorted(devs[d]['pets'])} for d in sorted(DEVS)], 'pets': [], 'kcal_on': kon,
         'pairing': board['pairing'], 'now': int(time.time()), 'app': app_html()[0],
         'v': zlib.crc32(json.dumps([PETS, CHIPS, FOOD, SORTS, HEALTH, SETTINGS['med_on'], MW.CHECK], sort_keys=True, default=str).encode())}   # like the board: changes with every change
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
def food_set(dev, b, since, kcal, name, extra=None):   # pets_set_food: within 10 min = correction, full = the oldest goes
    if not since:   # "from now on": always the newest entry (main/pets.c pets_set_food)
        since = int(time.time())
        if FOOD[dev][b] and since < FOOD[dev][b][-1]['since'] + 600: since = FOOD[dev][b][-1]['since'] + 600
    l = [f for f in FOOD[dev][b] if abs(f['since'] - since) >= 600]
    if len(l) >= 10: l = l[1:]
    e = {'since': since, 'kcal': round(kcal * 10) / 10, 'name': name, **{k: None for k in COMP}, 'parts': []}
    e.update({k: v for k, v in (extra or {}).items() if k in COMP + ('parts',)})
    l.append(e)
    FOOD[dev][b] = sorted(l, key=lambda f: f['since'])
def chips_out(): return [{'chip': x['chip'], 'name': PETS[x['pet']]['name'], 'pet': x['pet']} for x in CHIPS]

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, body, ctype='application/json', **hdr):
        if isinstance(body, (dict, list)): body = json.dumps(body).encode()
        self.send_response(code); self.send_header('Content-Type', ctype); self.send_header('Content-Length', str(len(body)))
        for k, v in hdr.items(): self.send_header(k.replace('_', '-'), v)
        self.end_headers(); self.wfile.write(body)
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
        if p == '/__hits': return self.send(200, HITS)
        if p == '/__app': APP['n'] = self.q('n', 0); return self.send(200, {'app': app_html()[0]})
        if p in ('/', '/index.html'):   # main/web.c h_index
            HITS['index'] += 1; tag, html = app_html(); hdr = {'ETag': f'"{tag}"', 'Cache_Control': 'max-age=604800'}
            if tag in self.headers.get('If-None-Match', ''): return self.send(304, b'', 'text/html; charset=utf-8', **hdr)
            return self.send(200, html, 'text/html; charset=utf-8', **hdr)
        if p == '/api/state': return self.send(200, state(self.dev()))
        if p == '/api/events': return self.send(200, [{**e, 'pet': pet_of(e)} for e in EVENTS[:self.q('limit', 3000)]])   # newest first, like the board
        if p == '/api/settings': return self.send(200, SETTINGS)
        if p == '/api/cat': return self.send(200, cat(self.q('pet', 0)))
        if p == '/api/food': return self.send(200, food(self.dev()))
        if p == '/api/chips': return self.send(200, chips_out())
        if p == '/api/fill': return self.send(200, fill_out(self.dev()))
        if p == '/api/info': return self.send(200, {'api': 1, 'fw': 'Mock', 'variant': 'milow', 'id': '131415', 'name': 'OpenCatFeed', 'token_on': bool(TOKEN['t'])})
        if p == '/api/token': return self.send(200, {'on': bool(TOKEN['t']), **({'token': TOKEN['t']} if TOKEN['t'] and self.authed() else {})})
        if p == '/api/learn': return self.send(200, {'remaining': max(0, int(LEARN['until'] - time.time()))})
        if p == '/api/storage': return self.send(200, {**STORAGE, 'ota_allowed': SETTINGS['ota_allowed'], 'archive_on': SETTINGS['sd_archive']})
        if p == '/api/photo':
            x = PETS.get(self.q('pet', 0))
            return self.send(200, x['jpg'], 'image/jpeg') if x and x['jpg'] else self.send(404, b'kein Foto', 'text/plain')
        if p == '/api/sorts': return self.send(200, {'v': board['v'], 'max': 16, 'sorts': SORTS})
        if p == '/__nocard': CARD['in'] = False; return self.send(200, {'card': False})
        if p == '/__card': CARD['in'] = True; return self.send(200, {'card': True})
        if p == '/api/extras': pet = self.q('pet', 0); return self.send(200, {'pet': pet, 'v': board['v'], 'extras': hl(pet)['extras']})
        if p == '/api/meds': return self.send(200, med_state(self.q('pet', 0)))
        if p == '/api/litter': return self.send(200, litter_out(self.q('pet', 0)))
        if p == '/api/diary':
            if not CARD['in']: return self.send(200, {'ready': False, 'more': False, 'entries': []})
            pet, before, limit = self.q('pet', -1), self.q('before', 0), min(30, self.q('limit', 20))
            l = [e for e in reversed(DIARY) if (pet < 0 or e['pet'] == pet) and (not before or e['id'] < before)]
            return self.send(200, {'ready': True, 'more': len(l) > limit, 'entries': l[:limit]})
        if p == '/api/diary/photo':
            b = PHOTOS.get(self.q('id', 0))
            return self.send(200, b, 'image/jpeg') if b else self.send(404, b'kein Foto', 'text/plain')
        if p == '/__board':   # pet 0 at the top (older tests), everything else below
            x = PETS.get(0) or NEW_PET()
            return self.send(200, {**cat(0), 'jpg_len': len(x['jpg']), 'thumb_len': len(x['thumb']), 'log': board['log'], 'food': FOOD[0],
                                   'foods': FOOD, 'pets': {k: cat(k) for k in PETS if exists(k)}, 'devs': sorted(DEVS),
                                   'bowls': (DEVS.get(0) or STATE0)['bowls'], 'chips': chips_out(), 'sorts': SORTS, 'health': HEALTH, 'diary': DIARY, 'photos': sorted(PHOTOS), 'card': CARD['in'], 'settings': SETTINGS, 'build': STORAGE['build']})
        fp, root = os.path.realpath(os.path.join(WEB, p.lstrip('/'))), os.path.realpath(WEB)
        if fp.startswith(root + os.sep) and os.path.isfile(fp): return self.send(200, open(fp, 'rb').read(), 'application/octet-stream')   # never outside web/ ("/../")
        self.send(404, b'', 'text/plain')
    def authed(self):   # web_auth_ok: header "Bearer <token>" or cookie ocf_token
        t = TOKEN['t']
        if not t: return True
        if self.headers.get('Authorization', '') == 'Bearer ' + t: return True
        return ('ocf_token=' + t) in (self.headers.get('Cookie') or '').replace(' ', '').split(';')
    def do_POST(self):
        p, q = (self.path.split('?') + [''])[:2]
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        bad = lambda t=b'Angaben ungueltig': self.send(400, t, 'text/plain')
        if p.startswith('/api/') and not self.authed():
            board['log'].append('401'); return self.send(401, b'Zugangsschluessel fehlt oder falsch', 'text/plain')
        if p == '/api/token':
            j = json.loads(body or b'{}'); on = j.get('on', bool(TOKEN['t']))
            if not isinstance(on, bool): return bad()
            if on and (not TOKEN['t'] or j.get('renew')):
                import random, string; TOKEN['t'] = ''.join(random.choice(string.ascii_letters + string.digits) for _ in range(32))
            elif not on: TOKEN['t'] = ''
            board['log'].append('token'); return self.send(200, {'on': bool(TOKEN['t']), **({'token': TOKEN['t']} if TOKEN['t'] else {})})
        if p == '/api/learn':
            j = json.loads(body or b'{}'); sec = j.get('seconds')
            if not isinstance(sec, int) or not 0 <= sec <= 120: return bad()
            LEARN['until'] = time.time() + sec if sec else 0; board['log'].append('learn')
            return self.send(200, {'remaining': max(0, int(LEARN['until'] - time.time()))})
        if p == '/api/wifi/reset': board['log'].append('wifi_reset'); return self.send(200, {'ok': True})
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
            DK = ('sex', 'neutered', 'birth', 'activity', 'outdoor', 'bcs', 'rib_mm', 'leg_mm', 'conditions', 'weight_auto')
            if any(k in j for k in DK):   # profile details (1.8.0), checked like web.c
                d = dict(x.get('det') or {'neutered': None, 'activity': 'normal'})
                ok = (j.get('sex', 'm') in ('m', 'f', None) and j.get('neutered', True) in (True, False, None)
                      and j.get('activity', 'normal') in ('traege', 'normal', 'aktiv') and isinstance(j.get('outdoor', False), bool)
                      and (j.get('bcs') is None or (isinstance(j['bcs'], int) and 1 <= j['bcs'] <= 9))
                      and all(isinstance(j.get(k, 0), int) and 0 <= j.get(k, 0) <= m for k, m in (('rib_mm', 1500), ('leg_mm', 600))))
                b = j.get('birth')
                if b not in (None, '') and not (isinstance(b, str) and len(b) == 7 and b[4] == '-' and 1 <= int(b[5:]) <= 12): ok = False
                if not isinstance(j.get('conditions', ''), str) or len(j.get('conditions', '').encode()) > 95: ok = False
                if not isinstance(j.get('weight_auto', True), bool): ok = False
                if not ok: return bad()
                d.update({k: j[k] for k in DK if k in j}); d['birth'] = d.get('birth') or None
                x['det'] = d; board['log'].append('details')
            if 'food' in j: return bad()   # 1.4.x had the food on the animal; since 1.5.0 /api/food
            board['v'] += 1; return self.send(200, cat(pet))
        if p == '/api/pet/delete':
            pet = json.loads(body or b'{}').get('pet')
            ok = isinstance(pet, int) and 0 <= pet < 4
            if ok: CHIPS[:] = [c for c in CHIPS if c['pet'] != pet]; PETS.pop(pet, None); HEALTH.pop(pet, None); board['v'] += 1; board['log'].append('pet_delete')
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
                parts = j.get('parts') or []
                if parts and (len(parts) > 4 or sum(x.get('pct', 0) for x in parts) != 100): return bad(b'Futter ungueltig')
                food_set(dev, b, int(j.get('since') or 0), k, n, j); board['log'].append('food')
            board['v'] += 1; return self.send(200, food(dev))
        if p == '/api/sorts':   # pets_sort_save / pets_sort_delete
            j = json.loads(body or b'{}')
            if 'delete' in j:
                key = 'id' if isinstance(j['delete'], int) else 'name'
                if not any(s[key] == j['delete'] for s in SORTS): return bad(b'Sorte ungueltig')
                SORTS[:] = [s for s in SORTS if s[key] != j['delete']]; board['log'].append('sort_delete')
            else:
                k, n = j.get('kcal'), j.get('name')
                if not isinstance(k, (int, float)) or not 0 < k <= 900 or not isinstance(n, str) or not n or len(n.encode()) >= 40: return bad(b'Sorte ungueltig')
                old = next((s for s in SORTS if s['id'] == j['id']), None) if 'id' in j else next((s for s in SORTS if s['name'] == n), None)
                # like the board (pets.c): on a change a field left out keeps its value, null = unknown
                comp = {c: j.get(c, old.get(c) if old else None) for c in COMP}
                if any(v is not None and not (isinstance(v, (int, float)) and 0 <= v <= 100) for v in comp.values()): return bad(b'Sorte ungueltig')
                if all(v is not None for v in comp.values()) and sum(comp.values()) > 100.5: return bad(b'Sorte ungueltig')
                add = j.get('add', old.get('add', []) if old else []) or []
                if len(add) > 4 or any(not a.get('n') or len(a['n'].encode()) > 15 or a.get('u') not in ('mg/kg', 'IE/kg', 'µg/kg', 'g/kg', '%') or not a.get('v', -1) >= 0 for a in add): return bad(b'Sorte ungueltig')
                if 'id' in j and not old: return bad(b'Sorte unbekannt')
                if not old:
                    if len(SORTS) >= 16: return bad(b'Liste voll')
                    old = {'id': next(i for i in range(1, 256) if all(s['id'] != i for s in SORTS))}; SORTS.append(old)
                old.update({'name': n, 'kcal': round(k * 10) / 10, **comp, 'add': add})
                board['log'].append('sort')
            board['v'] += 1; return self.send(200, {'v': board['v'], 'max': 16, 'sorts': SORTS})
        if p in ('/api/extras', '/api/meds'):
            j = json.loads(body or b'{}'); pet = self.q('pet', j.get('pet', 0))
            if not exists(pet): return bad(b'kein Tier')
            if p == '/api/extras':
                l = j.get('extras')
                if not isinstance(l, list) or len(l) > 6 or any(not x.get('name') or len(x['name'].encode()) > 23 or len((x.get('note') or '').encode()) > 31 or x.get('unit') not in ('g', 'mg', 'µg', 'ml', 'Stück', 'Tropfen', 'IE') or not 0 < x.get('amount', 0) <= 6500 for x in l): return bad(b'Zusaetze ungueltig')
                hl(pet)['extras'] = l; board['v'] += 1; board['log'].append('extras')
                return self.send(200, {'pet': pet, 'v': board['v'], 'extras': l})
            l = j.get('meds')
            date = lambda v: v is None or v == '' or (isinstance(v, str) and len(v) == 10 and v[4] == '-' and v[7] == '-')
            if not isinstance(l, list) or len(l) > 6 or any(not m.get('name') or len(m['name'].encode()) > 23 or len((m.get('dose') or '').encode()) > 15 or not (0 if m.get('on_demand') else 1) <= len(m.get('times', [])) <= 4 or not date(m.get('start')) or not date(m.get('end')) for m in l): return bad(b'Plaene ungueltig')
            hl(pet)['meds'] = l; board['v'] += 1; board['log'].append('meds')
            return self.send(200, med_state(pet))
        if p == '/api/meds/given':   # a dose without the diary (no SD card)
            j = json.loads(body or b'{}'); pet = j.get('pet', -1)
            if not exists(pet): return bad(b'Tier unbekannt')
            hl(pet)['given'] = int(j.get('t') or time.time()); board['log'].append('med_given'); return self.send(200, med_state(pet))
        if p in ('/api/weight/mark', '/api/weight/check'):
            code, out = MW.post(p, json.loads(body or b'{}'), PETS, lambda k: hl(k)['litter'], exists)
            if code != 200: return self.send(code, out, 'text/plain')
            board['v'] += 1; board['log'].append(p[12:]); return self.send(200, out or litter_out(json.loads(body)['pet']))
        if p in ('/api/litter', '/api/weight'):
            j = json.loads(body or b'{}'); pet = j.get('pet', -1)
            if not exists(pet): return bad(b'kein Tier')
            t = int(j.get('t') or time.time()); d = hl(pet)['litter'].setdefault(day_of(t), {'day': day_of(t), 'weight_g': 0, 'visits': 0, 'urine': 0, 'feces': 0, 'secs': 0, 'src': 0})
            w = int(j.get('weight_g') or 0)
            if p == '/api/weight':
                if not 0 < w <= 65000: return bad(b'Gewicht ungueltig')
                MW.hand_weight(d, w); PETS[pet]['weight_g'] = w; board['log'].append('weight')
            else:
                kind = {'urine': 1, 'feces': 2, 'both': 3}.get(j.get('kind'), 0)
                d['visits'] += 1; d['urine'] += kind & 1; d['feces'] += kind >> 1; d['secs'] += int(j.get('secs') or 0)
                if w: MW.box_weight(d, w)
                x = PETS[pet]   # 1.9.0: a recent scale weight becomes the profile weight unless "by hand" (pets_weight_from_scale)
                w = MW.scale_weight(hl(pet)['litter'], d['day'])   # the box value of the day if it counts, not by hand
                if t + 86400 >= time.time() and MW.from_scale(x, w): board['log'].append('weight_scale')
                board['log'].append('litter')
            board['v'] += 1; return self.send(200, litter_out(pet))
        if p == '/api/diary' or p == '/api/diary/delete':
            if not CARD['in']: return self.send(409, b'Keine SD-Karte', 'text/plain')
            j = json.loads(body or b'{}')
            if p == '/api/diary/delete':
                if not any(e['id'] == j.get('id') for e in DIARY): return self.send(404, b'Eintrag unbekannt', 'text/plain')
                DIARY[:] = [e for e in DIARY if e['id'] != j.get('id')]; PHOTOS.pop(j.get('id'), None)
                return self.send(200, {'ok': True})
            blen = lambda k, m: len((j.get(k) or '').encode()) <= m   # byte limits of diary_entry_t
            if not exists(j.get('pet', -1)) or j.get('kind') not in ('obs', 'med') or not j.get('cat') or not (blen('cat', 23) and blen('text', 239) and blen('dose', 15)): return bad(b'Eintrag ungueltig')
            e = {'id': max([x['id'] for x in DIARY] + [0]) + 1, 't': int(j.get('t') or time.time()), 'pet': j['pet'], 'kind': j['kind'],
                 'cat': j.get('cat', ''), 'text': j.get('text', ''), 'dose': j.get('dose', ''), 'photo': False}
            DIARY.append(e)
            if e['kind'] == 'med': hl(e['pet'])['given'] = e['t']
            board['log'].append('diary'); return self.send(200, e)
        if p == '/api/diary/photo':
            if not CARD['in']: return self.send(409, b'Keine SD-Karte', 'text/plain')
            i = self.q('id', 0); e = next((x for x in DIARY if x['id'] == i), None)
            if not e or body[:2] != b'\xff\xd8' or len(body) > 300 * 1024: return bad(b'Foto ungueltig')
            PHOTOS[i] = body; e['photo'] = True; board['log'].append('diary_photo'); return self.send(200, {'ok': True})
        if p == '/api/storage/format':
            if json.loads(body or b'{}').get('confirm') != 'FORMATIEREN': return bad(b'Bestaetigung fehlt')
            DIARY.clear(); PHOTOS.clear(); board['log'].append('format'); return self.send(200, {'ok': True, 'error': ''})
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
        if p == '/api/settings':
            patch = json.loads(body or b'{}')
            if 'lang' in patch and patch['lang'] not in ('de', 'en'): return self.send(400, {'error': 'lang'})
            SETTINGS.update(patch); return self.send(200, SETTINGS)
        if p == '/api/pair': board['pairing'] = 120; board['log'].append('pair'); return self.send(200, {'ok': True, 'pairing': 120})
        if p == '/api/forget':   # unpair: its food goes, animals and history stay
            d = json.loads(body or b'{}').get('dev')
            board['forgot'].append(d); DEVS.pop(d, None)
            if d in FOOD: FOOD[d] = [[], []]
            board['log'].append('forget'); return self.send(200, {'ok': True})
        if p == '/__event':   # tests: one feeder event as the board logs it (newest first), e.g. with "refill";
            j = json.loads(body or b'{}')   # {"at": i, ...}: change the i-th newest instead (other grams after taring)
            if 'at' in j: EVENTS[j.pop('at')].update(j)
            else: EVENTS.insert(0, j)
            board['v'] += 1; return self.send(200, {'ok': True})
        if p == '/api/fill':
            j = json.loads(body or b'{}'); dev = j.get('dev', self.dev()); c = dict(FILL.get(dev, {'on': False, 'can_g': 70}))
            if 'on' in j:
                if not isinstance(j['on'], bool): return self.send(400, b'Angaben ungueltig', 'text/plain')
                c['on'] = j['on']
            if 'can_g' in j:
                if not (isinstance(j['can_g'], (int, float)) and 20 <= j['can_g'] <= 500): return self.send(400, b'Angaben ungueltig', 'text/plain')
                c['can_g'] = int(j['can_g'])
            FILL[dev] = c; board['log'].append('fill'); return self.send(200, fill_out(dev))
        if p == '/api/target':
            j = json.loads(body or b'{}'); dev = j.get('dev', self.dev())
            if not (0 <= j.get('grams', -1) <= 500) or dev not in DEVS: return self.send(200, {'ok': False})
            DEVS[dev]['target_r' if j.get('bowl') else 'target_l'] = j['grams']; return self.send(200, {'ok': True})
        self.send(404, b'', 'text/plain')
    def do_DELETE(self):
        if not self.authed(): return self.send(401, b'Zugangsschluessel fehlt oder falsch', 'text/plain')
        if self.path.split('?')[0] == '/api/photo':
            x = PETS.get(self.q('pet', 0))
            if x: x['jpg'] = x['thumb'] = b''
            board['v'] += 1; board['log'].append('delete'); return self.send(200, cat(self.q('pet', 0)))
        self.send(404, b'', 'text/plain')
http.server.ThreadingHTTPServer(('127.0.0.1', PORT), H).serve_forever()
