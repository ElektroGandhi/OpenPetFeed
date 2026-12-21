"""Prüft die Ausgabe von tools/test_mqtt_ha.c: Discovery-JSON gültig, Pflichtfelder vorhanden,
Vorlagen (Jinja2 wie in Home Assistant) liefern auf dem Zustand die erwarteten Werte, Befehle aus
Home Assistant werden streng geprüft, Mahlzeit-Meldungen nur für echte Mahlzeiten, Gesundheit je Tier
(Medikament, Klo) samt Klo-Besuchen aus Home Assistant, Neustart des Clients."""
import json, re, sys
from jinja2 import Template

alle = open(sys.argv[1]).read().splitlines()
pubs_q = [l.split('\t') for l in alle if l.startswith('PUB\t')]   # since 1.13.6: PUB <topic> <payload> <retain> q<QoS>
alle = [re.sub(r'\tq\d$', '', l) if l.startswith('PUB\t') else l for l in alle]   # the checks below read four fields
k_off, k_on, m_off, m_on = alle.index('KCAL_OFF'), alle.index('KCAL_ON'), alle.index('MED_OFF'), alle.index('MED_ON')
h_beg, h_end = alle.index('HEALTH'), alle.index('HEALTH_END')
lines, nach = alle[:k_off], alle[k_off:k_on]   # before / after switching calorie tracking off
def val(tag):
    return json.loads(next(l.split('\t', 1)[1] for l in lines if l.startswith(tag + '\t')))
state, state_nm, state2 = val('STATE'), val('STATE_NO_MEAL'), val('STATE2')
tier1, tier2 = val('TIER1'), val('TIER2')
expect = {'weight_l': '42.4', 'weight_r': '0', 'battery': '5.6', 'last_meal': '6.3', 'last_meal_secs': '74',
          'last_meal_time': '2026-11-18T11:06:40+00:00', 'lid': 'ON', 'cat': 'ON', 'online': 'ON', 'target_l': '40', 'target_r': '35',
          'kcal_today': '12.3', 'last_meal_kcal': '23.6'}
ok = True
def check(c, msg):
    global ok
    print(('OK   ' if c else 'FEHL ') + msg)
    ok &= bool(c)
check(not any(l.startswith('FEHLER') for l in lines), 'kein Publish ohne gültigen Client')
disc_all = [l.split('\t') for l in lines if l.startswith('PUB') and l.split('\t')[1].startswith('homeassistant/')]
disc = [d for d in disc_all if d[2]]
gone = [d for d in disc_all if not d[2]]
g_feed = [d for d in gone if '_n3/' in d[1] or '_n4/' in d[1]]
g_tier = [d for d in gone if '_tier3/' in d[1] or '_tier4/' in d[1]]
g_goal = [d for d in gone if d[1].endswith('/kcal_goal_pct/config') and ('/opencatfeed_131415/' in d[1] or '_n2/' in d[1])]
check(len(g_feed) == 30 and len(g_tier) == 38 and len(g_goal) == 2 and len(gone) == 70 and all(d[3] == '1' for d in gone),
      f'leere Konfigurationen: Napf 3+4 {len(g_feed)}/30, Tier 3+4 {len(g_tier)}/38, Tagesziel je Napf (alt, jetzt je Tier) {len(g_goal)}/2, gesamt {len(gone)}/70')
check(len(disc) == 66 and all(d[3] == "1" for d in disc), f'{len(disc)} Discovery-Nachrichten (erwartet 2 Näpfe x 14 + 2 Tiere x 19), alle retained')
n2 = [d for d in disc if '/opencatfeed_131415_n2/' in d[1]]
c2 = {d[1].split('/')[3]: json.loads(d[2]) for d in n2}
check(len(n2) == 14 and c2['cat']['name'] == 'Hund am Napf' and c2['cat']['icon'] == 'mdi:dog'
      and c2['weight_l']['device']['name'] == 'OpenCatFeed Napf 2 Aayla' and c2['weight_l']['state_topic'] == 'opencatfeed/131415/n2/state'
      and c2['tare']['command_topic'] == 'opencatfeed/131415/n2/cmd/tare' and c2['weight_l']['unique_id'] == 'opencatfeed_131415_n2_weight_l',
      'Napf 2 (Hund Aayla): eigenes Gerät, eigene Topics, Hund statt Katze')
c1 = {d[1].split('/')[3]: json.loads(d[2]) for d in disc if '/opencatfeed_131415/' in d[1]}
check(c1['weight_l']['unique_id'] == 'opencatfeed_131415_weight_l' and c1['weight_l']['state_topic'] == 'opencatfeed/131415/state'
      and c1['cat']['name'] == 'Katze am Napf', 'Napf 1: Kennungen und Topics wie vor 1.4.0 (Home Assistant behält die Entitäten)')
check(state2.get('kcal_today') is None and 'last_meal_g' not in state2, 'Napf 2: ohne bekanntes Futter keine Kalorien, keine Mahlzeit von Napf 1')
t1 = {d[1].split('/')[3]: json.loads(d[2]) for d in disc if '/opencatfeed_131415_tier1/' in d[1]}
t2 = {d[1].split('/')[3]: json.loads(d[2]) for d in disc if '/opencatfeed_131415_tier2/' in d[1]}
check(len(t1) == 19 and t1['kcal_today']['device']['name'] == 'Milow' and t1['kcal_today']['state_topic'] == 'opencatfeed/131415/tier1/state'
      and t1['kcal_today']['unique_id'] == 'opencatfeed_131415_tier1_kcal_today' and t1['g_today']['icon'] == 'mdi:cat'
      and t1['kcal_today']['device']['model'] == 'Tier (OpenCatFeed)' and len(t2) == 19 and t2['g_today']['icon'] == 'mdi:dog',
      'je Tier ein eigenes Gerät (Name = Tier), eigene Topics und Kennungen')
r = lambda cfg, st: Template(cfg['value_template']).render(value_json=st).strip()
want1 = {'g_today': '10.1', 'meals_today': '3', 'last_meal_time': '2026-11-18T11:06:40+00:00', 'last_feeder': '1',
         'kcal_today': '12.3', 'kcal_goal': '250', 'kcal_goal_pct': '5'}
got1 = {k: r(t1[k], tier1) for k in want1}
check(got1 == want1, f'Milow heute (Vorlagen auf dem Zustand): {got1}')
got2 = {k: r(t2[k], tier2) for k in ('g_today', 'kcal_today', 'kcal_goal', 'last_feeder')}
check(got2 == {'g_today': '30', 'kcal_today': 'None', 'kcal_goal': 'None', 'last_feeder': '2'},
      f'Aayla: Futter unbekannt, kein Ziel -> unbekannt statt 0: {got2}')
for _, topic, payload, retain in disc:
    obj = topic.split('/')[3]
    if '_n2/' in topic or '_tier' in topic: continue   # values are checked for feeder 1 (animals above)
    try:
        cfg = json.loads(payload)
    except Exception as e:
        check(False, f'{obj}: kein gültiges JSON ({e})'); continue
    need = ['name', 'unique_id', 'availability_topic', 'device']
    need += ['command_topic'] if topic.startswith('homeassistant/button') else ['state_topic', 'value_template']
    missing = [k for k in need if k not in cfg]
    if 'object_id' in cfg: missing.append('object_id (veraltet) entfernen')
    msg = f'{obj:15s} JSON ok' + (f', FEHLT {missing}' if missing else '')
    if 'value_template' in cfg:
        v = Template(cfg['value_template']).render(value_json=state).strip()
        msg += f', Wert {v!r}'
        if obj in expect and v != expect[obj]:
            missing.append(f'erwartet {expect[obj]!r}')
            msg += f' != {expect[obj]!r}'
        if obj.startswith('last_meal'):   # before the first meal: "None" -> unknown in Home Assistant
            nm = Template(cfg['value_template']).render(value_json=state_nm).strip()
            msg += f', ohne Mahlzeit {nm!r}'
            if nm != 'None': missing.append('ohne Mahlzeit nicht None')
    check(not missing, msg)
cmds = [l.split('\t', 1)[1] for l in lines if l.startswith('CMD')]
check(cmds == ['zero dev=0 which=3', 'target dev=0 bowl=0 grams=45.0', 'target dev=0 bowl=1 grams=30.5',
               'zero dev=1 which=3', 'target dev=1 bowl=1 grams=20.0'],
      f'Befehle aus HA: {cmds} (ungültige Werte, fremdes Gerät, Napf 9, falscher Tara-Inhalt abgelehnt; Napf 2 über /n2/)')
bad_q = [p[1] for p in pubs_q if len(p) > 4 and p[3] == '1' and p[4] != 'q0']
check(pubs_q and all(len(p) > 4 for p in pubs_q) and not bad_q,
      f'Retained (Discovery, Zustand) mit QoS 0, nie in der Outbox auf dem Heap: {bad_q[:3]}')
check(all(p[4] == 'q1' for p in pubs_q if '/meal' in p[1] and p[3] == '0'), 'Mahlzeiten mit QoS 1')
check(any(l.startswith('SUB\topencatfeed/131415/cmd/#') for l in lines) and any(l.startswith('SUB\topencatfeed/131415/+/cmd/#') for l in lines),
      'Befehls-Topics abonniert (Napf 1 und weitere)')
check(any(l.startswith('PUB\topencatfeed/131415/status\tonline\t1') for l in lines), 'Status online (retained), LWT offline')
meals = [json.loads(l.split('\t')[2]) for l in lines if l.startswith('PUB\topencatfeed/131415/meal\t')]
want = [(10.1, 8.6, 1.5, 95, '0102030405060f', 33.4, 1, 'Milow'), (1.0, 1.0, 0, 40, None, 3.8, 1, 'Milow'), (6.0, 6.0, 0, 50, None, 22.5, 1, 'Milow')]
got = [(m['eaten_g'], m['eaten_l'], m['eaten_r'], m['secs'], m.get('chip'), m.get('kcal'), m.get('pet'), m.get('pet_name')) for m in meals]
meals2 = [json.loads(l.split('\t')[2]) for l in lines if l.startswith('PUB\topencatfeed/131415/n2/meal\t')]
check(len(meals2) == 1 and meals2[0]['eaten_g'] == 30.0 and 'kcal' not in meals2[0] and meals2[0].get('pet_name') == 'Aayla',
      f'Napf 2: Mahlzeit unter /n2/meal, Tier Aayla, ohne Futter keine kcal: {meals2}')
check(got == want, f'Mahlzeit-Meldungen: {got} (nur echte Mahlzeiten wie in der Statistik: Nettogewicht nach Tara, '
                   'große Schale = eine Schale, Chip; nicht Nachfüllen/Schnuppern/Alt-Eintrag)')
# calorie tracking off: kcal entities removed, other entities stay, states without kcal
off_disc = [l.split('\t') for l in nach if l.startswith('PUB\thomeassistant/')]
off_gone = {d[1] for d in off_disc if not d[2]}
need_gone = {'homeassistant/sensor/opencatfeed_131415/kcal_today/config', 'homeassistant/sensor/opencatfeed_131415/last_meal_kcal/config',
             'homeassistant/sensor/opencatfeed_131415_tier1/kcal_today/config', 'homeassistant/sensor/opencatfeed_131415_tier1/kcal_goal/config',
             'homeassistant/sensor/opencatfeed_131415_tier1/kcal_goal_pct/config', 'homeassistant/sensor/opencatfeed_131415_n2/kcal_today/config'}
off_kept = {d[1] for d in off_disc if d[2]}
st_off, t1_off = json.loads(next(l.split('\t', 1)[1] for l in nach if l.startswith('STATE_OFF\t'))), json.loads(next(l.split('\t', 1)[1] for l in nach if l.startswith('TIER1_OFF\t')))
check(need_gone <= off_gone and 'homeassistant/sensor/opencatfeed_131415_tier1/g_today/config' in off_kept
      and 'homeassistant/sensor/opencatfeed_131415/weight_l/config' in off_kept
      and not any(k.startswith('kcal') or k == 'last_meal_kcal' for k in st_off) and not any(k.startswith('kcal') for k in t1_off)
      and 'last_meal_g' in st_off and t1_off.get('g_today') == 10.1,
      f'Kalorien-Tracking aus: kcal-Entitäten entfernt ({len(need_gone & off_gone)}/{len(need_gone)}), Gramm bleiben, Zustände ohne kcal')
# ---- health per animal (1.7.0): medication only with med_on, litter box always
def comp_cfg(tier):
    return {d[1].split('/')[3]: (d[1].split('/')[1], json.loads(d[2])) for d in disc if f'/opencatfeed_131415_tier{tier}/' in d[1]}
HEALTH = {'med_due': ('binary_sensor', 'Medikament fällig', {'device_class': 'problem'}),
          'med_next': ('sensor', 'Nächste Gabe', {'device_class': 'timestamp'}),
          'litter_weight': ('sensor', 'Gewicht (Klo)', {'unit_of_measurement': 'g', 'device_class': 'weight', 'state_class': 'measurement'}),
          'litter_visits_today': ('sensor', 'Klo-Besuche heute', {'state_class': 'measurement'}),
          # 1.8.0: weight from the profile and the ideal weight
          'weight': ('sensor', 'Gewicht', {'unit_of_measurement': 'g', 'device_class': 'weight', 'state_class': 'measurement'}),
          'ideal_weight': ('sensor', 'Idealgewicht', {'unit_of_measurement': 'g', 'device_class': 'weight', 'state_class': 'measurement'}),
          # 1.8.0: profile, conditions, age, body condition, body fat, last dose
          'profile': ('sensor', 'Profil', {}), 'conditions': ('sensor', 'Erkrankungen', {}),
          'age': ('sensor', 'Alter', {'unit_of_measurement': 'Jahre'}), 'bcs': ('sensor', 'Körperzustand', {'state_class': 'measurement'}),
          'body_fat': ('sensor', 'Körperfett', {'unit_of_measurement': '%', 'state_class': 'measurement'}),
          'med_last': ('sensor', 'Letzte Gabe', {'device_class': 'timestamp'})}
bad = []
for tier, dn in ((1, 'Milow'), (2, 'Aayla')):
    cc = comp_cfg(tier)
    for obj, (comp, name, attrs) in HEALTH.items():
        if obj not in cc: bad.append(f'tier{tier}/{obj} fehlt'); continue
        cp, cfg = cc[obj]
        want = {'name': name, 'unique_id': f'opencatfeed_131415_tier{tier}_{obj}', 'state_topic': f'opencatfeed/131415/tier{tier}/state',
                'availability_topic': 'opencatfeed/131415/status', **attrs}
        for k in ('unit_of_measurement', 'device_class', 'state_class'): want.setdefault(k, None)
        got = {k: cfg.get(k) for k in want}
        if cp != comp or got != want or cfg['device']['name'] != dn or 'value_template' not in cfg:
            bad.append(f'tier{tier}/{obj}: {cp} {got} {cfg["device"]["name"]}')
check(not bad, 'Gesundheit je Tier: Medikament fällig (problem), Nächste Gabe (timestamp), Gewicht (Klo) (g, weight, measurement), '
               f'Klo-Besuche heute (measurement), Kennungen/Topics/Gerät wie die übrigen Tier-Entitäten {bad}')
hv1 = {k: r(t1[k], tier1) for k in HEALTH}
check(hv1 == {'med_due': 'ON', 'med_next': '2026-12-04T07:00:00+00:00', 'litter_weight': '4210', 'litter_visits_today': '3', 'weight': 'None', 'ideal_weight': 'None',
           'profile': 'Kater, kastriert, träge, Freigänger', 'conditions': 'Arthrose, Nierenschwäche', 'age': 'None', 'bcs': '6', 'body_fat': 'None',
           'med_last': '2026-12-04T05:00:00+00:00'},
      f'Milow: fällig, nächste Gabe, neuestes Gewicht (gestern, nicht das ältere), Besuche des Ortstags (00:30 in Berlin = 04.12.): {hv1}')
hv2 = {k: r(t2[k], tier2) for k in HEALTH}
check(hv2 == {'med_due': 'OFF', 'med_next': 'None', 'litter_weight': 'None', 'litter_visits_today': '0', 'weight': 'None', 'ideal_weight': 'None',
           'profile': 'None', 'conditions': 'keine', 'age': 'None', 'bcs': 'None', 'body_fat': 'None', 'med_last': 'None'},
      f'Aayla: kein Plan -> nicht fällig, keine Gabe unbekannt, nie gewogen unbekannt, heute kein Besuch = 0: {hv2}')
def phase(a, b):
    ph = alle[a:b]
    pubs = [l.split('\t') for l in ph if l.startswith('PUB\thomeassistant/')]
    states = [json.loads(l.split('\t')[2]) for l in ph if l.startswith('PUB\topencatfeed/131415/tier1/state\t')]
    return {d[1] for d in pubs if not d[2]}, {d[1] for d in pubs if d[2]}, states
MED_TOPICS = {f'homeassistant/{c}/opencatfeed_131415_tier{t}/{o}/config' for t in (1, 2) for c, o in (('binary_sensor', 'med_due'), ('sensor', 'med_next'), ('sensor', 'med_last'))}
off_g, off_k, off_st = phase(m_off, m_on)
check({t for t in off_g if '_tier' in t} == MED_TOPICS and not (off_k & MED_TOPICS) and 'homeassistant/sensor/opencatfeed_131415_tier1/litter_weight/config' in off_k
      and off_st and not any(k.startswith('med_') for k in off_st[-1]) and off_st[-1].get('litter_visits_today') == 3,
      f'Medikamente aus: die drei Medikament-Entitäten je Tier entfernt ({len(off_g & MED_TOPICS)}/6), Klo bleibt, Zustand ohne med_*')
on_g, on_k, on_st = phase(m_on, h_beg)
check(MED_TOPICS <= on_k and not (on_g & MED_TOPICS) and on_st and on_st[-1].get('med_due') is True,
      'Medikamente wieder an: Entitäten und Werte kommen zurück')
steps, cur = {}, None
for l in alle[h_beg:h_end]:
    if l.startswith('H\t'): cur = l.split('\t')[1]; steps[cur] = []
    elif cur and l.startswith('PUB\topencatfeed/131415/tier1/state\t'): steps[cur].append(json.loads(l.split('\t')[2]))
sv = lambda step, *keys: [tuple(st.get(k) for k in keys) for st in steps.get(step, [])]
check(sv('dose', 'med_due', 'med_next_iso') == [(False, '2026-12-03T23:30:10+00:00')],
      f'Gabe eingetragen (health_med_version neu): Zustand sofort neu {sv("dose", "med_due", "med_next_iso")}')
check(sv('planned', 'med_due') == [(True,)], f'geplante Zeit erreicht (10 s später, ohne neue Version): fällig sofort, nicht erst nach einer Minute {sv("planned", "med_due")}')
check(steps.get('quiet') == [], f'5 s später ohne neue Version: keine neue Abfrage, kein neuer Zustand (Flash nicht jede Sekunde) {steps.get("quiet")}')
check(sv('minute', 'med_due') == [(False,)], f'eine Minute später: neu abgefragt und gemeldet {sv("minute", "med_due")}')
check(sv('litter', 'litter_visits_today', 'litter_weight_g') == [(4, 4210)], f'Klo-Besuch (health_litter_version neu): Zustand sofort neu {sv("litter", "litter_visits_today")}')
check(steps.get('before_midnight') == [] and sv('midnight', 'litter_visits_today', 'litter_weight_g') == [(0, 4210)],
      f'Mitternacht in Berlin (23:00 UTC): Besuche heute auf 0, Gewicht bleibt {steps.get("before_midnight")} {sv("midnight", "litter_visits_today", "litter_weight_g")}')
check(sv('noclock', 'litter_visits_today', 'litter_weight_g') == [(None, 4210)], 'Uhr nicht von NTP: kein "heute" (Besuche unbekannt), Gewicht bleibt')
check(sv('discarded', 'litter_weight_g') == [(4300,)], f'seit 1.14.0: verworfenes Gewicht geht nicht an HA, das vorige gilt {sv("discarded", "litter_weight_g")}')
# ---- litter visits from Home Assistant: .../tierN/klo/set
klo, cur = {}, None
for l in alle[:alle.index('KLO_END')]:
    if l.startswith('KLO\t'): cur = l.split('\t')[1]; klo[cur] = []
    elif cur: klo[cur].append(l)
lit = lambda n: [l.split('\t')[1] for l in klo.get(n, []) if l.startswith('LITTER\t')]
logs = lambda n, lvl: [l for l in klo.get(n, []) if l.startswith(f'LOG\t{lvl} mqtt: litter visit')]
NOW = 1796340600
OK = {'ok_full': f'pet=0 t=1796000000 g=4200 secs=95 kind=1', 'ok_kg': f'pet=1 t={NOW} g=4250 secs=0 kind=2',
      'ok_round': f'pet=0 t={NOW} g=4201 secs=30 kind=3', 'ok_empty': f'pet=0 t={NOW} g=0 secs=0 kind=0',
      'ok_null': f'pet=0 t={NOW} g=0 secs=0 kind=0', 'ok_max': f'pet=0 t={NOW} g=30000 secs=3600 kind=0',
      'ok_g_wins': f'pet=0 t={NOW} g=4200 secs=0 kind=0', 'ok_soon': 'pet=0 t=1796344000 g=0 secs=0 kind=0',
      'ok_braces_in_text': f'pet=0 t={NOW} g=50 secs=0 kind=0', 'ok_nested_once': f'pet=0 t={NOW} g=60 secs=0 kind=0',
      'ok_noclock_t': 'pet=0 t=1796000000 g=11 secs=0 kind=0'}
wgt = lambda n: [l.split('\t')[1] for l in klo.get(n, []) if l.startswith('WEIGHT\t')]
check(wgt('ok_weight_only') == ['pet=0 t=1796000000 g=7800'] and not lit('ok_weight_only') and not wgt('bad_weight_only_empty')
      and not lit('bad_weight_only_empty') and not lit('bad_visit_text') and not wgt('bad_visit_text'),
      '1.10.3: {"visit": false} = nur Gewicht (kein Besuch), ohne Gewicht oder mit visit als Text verworfen')
got = {n: lit(n) for n in OK}
check(got == {n: [v] for n, v in OK.items()}, 'Klo-Besuch angenommen: Zeit (fehlt = jetzt), weight_kg -> g (gerundet), Sekunden gerundet, '
      f'urine/feces/both = 1/2/3, null = fehlt, Grenzen 30000 g / 3600 s, weight_g vor weight_kg, Klammern im Text: '
      f'{[n for n in OK if got[n] != [OK[n]]] or "alle"}')
check(all(len(logs(n, 'I')) == 1 for n in OK), f'je angenommenem Besuch genau eine Logzeile {[n for n in OK if len(logs(n, "I")) != 1] or ""}')
GROUPS = {'ungültiges JSON': ['bad_json', 'bad_trailing', 'bad_two', 'bad_array', 'bad_number', 'bad_empty'],
          'Werte außerhalb (negativ, > 30000 g, > 30 kg, Text, unendlich, > 3600 s, Art unbekannt, Zeit falsch/zukünftig)':
              ['bad_neg', 'bad_heavy', 'bad_heavy_kg', 'bad_g_text', 'bad_inf', 'bad_secs', 'bad_secs_neg', 'bad_kind', 'bad_kind_num',
               'bad_t_text', 'bad_t_neg', 'bad_t_old', 'bad_t_future', 'bad_visit_text'],
          'fremdes oder unbekanntes Tier/Topic (Tier 3 gibt es nicht, tier0/5/11, Napf, falsche Endung, fremdes Gerät)':
              ['bad_pet3', 'bad_pet5', 'bad_pet0', 'bad_pet11', 'bad_feeder', 'bad_suffix', 'bad_suffix2', 'bad_base'],
          'lange/verschachtelte/geteilte/retained Nachrichten, ohne Uhr ohne t':
              ['bad_long', 'bad_huge', 'bad_deep', 'bad_parts', 'bad_retained', 'bad_noclock']}
for g, names in GROUPS.items():
    missing = [n for n in names if n not in klo]
    taken = [n for n in names if lit(n)]
    check(not missing and not taken, f'Klo-Besuch abgelehnt: {g} {missing or ""}{taken or ""}')
check(len(klo) == len(OK) + sum(len(v) for v in GROUPS.values()) + 2, f'alle {len(klo)} Klo-Fälle ausgewertet (2 davon „nur Gewicht“)')
why = {n: (logs(n, 'W') or [''])[0] for n in ('bad_deep', 'bad_retained', 'bad_pet3', 'bad_huge', 'bad_noclock')}
check('(nesting)' in why['bad_deep'] and '(retained' in why['bad_retained'] and '(no such animal)' in why['bad_pet3']
      and '(length)' in why['bad_huge'] and '(no t and the clock' in why['bad_noclock'] and all(len(l) < 300 for l in why.values()),
      'Ablehnung mit Grund im Log (tief verschachtelt wird vor cJSON abgewiesen: Stapel der MQTT-Aufgabe), Logzeile gekürzt')
check(any(l == 'SUB\topencatfeed/131415/+/klo/set' for l in alle), 'Klo-Topic abonniert (…/tierN/klo/set)')
lines = alle
i_stop = next((i for i, l in enumerate(lines) if l == 'STOP'), -1)
configs = [l for l in lines if l.startswith('CONFIG')]
check(i_stop > 0 and lines[i_stop - 1].startswith('PUB\topencatfeed/131415/status\toffline') and len(configs) == 2
      and '192.0.2.11' in configs[1], 'Neue Broker-Daten: alter Client meldet offline, wird gestoppt, neuer startet')
sys.exit(0 if ok else 1)
