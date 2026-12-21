# Which weights count (firmware 1.14.0, main/health_weight.c and web_weight.c) for mock_board.py: marks by hand
# ("off" discarded, "ok" confirmed, kept as src bits 4/8 like the board), the automatic check of box weights against
# the days before (on by default), POST /api/weight/mark and /api/weight/check. Days: the mock's {day: {...}} per animal.
import datetime
OFF, OK, MARKS = 4, 8, 12
N, DAYS, MIN, PCT = 7, 14, 3, 5   # median of up to 7 earlier weights of the 14 days before, at least 3, more than 5 % off
CHECK = {'on': True}
dnum = lambda s: datetime.date.fromisoformat(s).toordinal()

def suspect(l, i):   # l newest first; earlier implausible days stay in the median, discarded ones do not
    x, v = l[i], []
    if not x['weight_g'] or x['src'] & (2 | OK): return False
    for d in l[i + 1:]:
        if len(v) >= N or dnum(x['day']) - dnum(d['day']) > DAYS: break
        if d['weight_g'] and not d['src'] & OFF: v.append(d['weight_g'])
    if len(v) < MIN: return False
    v.sort(); k = len(v)
    med = v[k // 2] if k & 1 else (v[k // 2 - 1] + v[k // 2]) // 2
    return abs(x['weight_g'] - med) * 100 > med * PCT

def days_out(days):   # GET /api/litter days: newest first, src without the marks, flag and counts
    l, out = sorted(days.values(), key=lambda d: d['day'], reverse=True), []
    for i, d in enumerate(l[:180]):
        s, sus = d['src'], suspect(l, i)
        out.append({**d, 'src': s & 3, 'flag': 'off' if s & OFF else 'ok' if s & OK else 'sus' if sus else '',
                    'counts': bool(d['weight_g']) and not s & OFF and not (sus and CHECK['on'])})
    return out

def box_weight(d, g):   # box_weight(): a discarded day (also by hand) starts afresh with a new value; else by hand wins,
    old = d['weight_g']  # else the lowest of the day
    if d['src'] & OFF:
        if g != old: d['weight_g'] = g; d['src'] &= ~(MARKS | 2)
    elif not d['src'] & 2 and (not d['src'] & 1 or g < old):
        d['weight_g'] = g
        if g != old: d['src'] &= ~OK
    d['src'] |= 1

def hand_weight(d, g): d['weight_g'] = g; d['src'] = (d['src'] | 2) & ~MARKS

def scale_weight(days, day):   # health_scale_weight: the box value of that day, if it is the newest day and counts
    l = days_out(days)
    return l[0]['weight_g'] if l and l[0]['day'] == day and l[0]['src'] == 1 and l[0]['counts'] else 0

def from_scale(x, w):   # pets_weight_from_scale: not "by hand", no jump over 20 %
    if w >= 500 and (x.get('det') or {}).get('weight_auto', True) is not False and (not x['weight_g'] or 0.8 * x['weight_g'] <= w <= 1.2 * x['weight_g']):
        x['weight_g'] = w; return True
    return False

def follow(x, days):   # profile_follow: the newest weight that counts, at most 7 days old, without the 20 % limit
    d = next((d for d in days_out(days) if d['counts']), None)
    if d and d['weight_g'] >= 500 and (x.get('det') or {}).get('weight_auto', True) is not False and \
            datetime.date.today().toordinal() - dnum(d['day']) <= 7:
        x['weight_g'] = d['weight_g']

def post(p, j, pets, days_of, exists):   # -> (status, json or error text); None as json: send the litter days of j['pet']
    if p == '/api/weight/check':
        if not isinstance(j.get('on'), bool): return 400, b'on ist true oder false'
        CHECK['on'] = j['on']
        for k in pets:
            if exists(k): follow(pets[k], days_of(k))
        return 200, {'ok': True, 'check': CHECK['on']}
    pet, day, m = j.get('pet', -1), j.get('day'), {'off': OFF, 'ok': OK, 'auto': 0}.get(j.get('mark'))
    if not exists(pet): return 400, b'Tier fehlt oder unbekannt'
    try: datetime.date.fromisoformat(day)
    except (TypeError, ValueError): return 400, b'Tag ungueltig (JJJJ-MM-TT)'
    if m is None: return 400, b'mark ist off, ok oder auto'
    d = days_of(pet).get(day)
    if not d or not d['weight_g']: return 400, b'An diesem Tag kein Gewicht (oder Speicher voll)'
    d['src'] = d['src'] & ~MARKS | m
    follow(pets[pet], days_of(pet))
    return 200, None
