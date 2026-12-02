"""Prüft die Ausgabe von tools/test_mqtt_ha.c: Discovery-JSON gültig, Pflichtfelder vorhanden,
Vorlagen (Jinja2 wie in Home Assistant) liefern auf dem Zustand die erwarteten Werte, Befehle aus
Home Assistant werden streng geprüft, Mahlzeit-Meldungen nur für echte Mahlzeiten, Neustart des Clients."""
import json, sys
from jinja2 import Template

alle = open(sys.argv[1]).read().splitlines()
k_off = alle.index('KCAL_OFF')
lines, nach = alle[:k_off], alle[k_off:]   # before / after switching calorie tracking off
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
check(len(g_feed) == 30 and len(g_tier) == 14 and len(g_goal) == 2 and len(gone) == 46 and all(d[3] == '1' for d in gone),
      f'leere Konfigurationen: Napf 3+4 {len(g_feed)}/30, Tier 3+4 {len(g_tier)}/14, Tagesziel je Napf (alt, jetzt je Tier) {len(g_goal)}/2, gesamt {len(gone)}/46')
check(len(disc) == 42 and all(d[3] == "1" for d in disc), f'{len(disc)} Discovery-Nachrichten (erwartet 2 Näpfe x 14 + 2 Tiere x 7), alle retained')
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
check(len(t1) == 7 and t1['kcal_today']['device']['name'] == 'Milow' and t1['kcal_today']['state_topic'] == 'opencatfeed/131415/tier1/state'
      and t1['kcal_today']['unique_id'] == 'opencatfeed_131415_tier1_kcal_today' and t1['g_today']['icon'] == 'mdi:cat'
      and t1['kcal_today']['device']['model'] == 'Tier (OpenCatFeed)' and len(t2) == 7 and t2['g_today']['icon'] == 'mdi:dog',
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
lines = alle
i_stop = next((i for i, l in enumerate(lines) if l == 'STOP'), -1)
configs = [l for l in lines if l.startswith('CONFIG')]
check(i_stop > 0 and lines[i_stop - 1].startswith('PUB\topencatfeed/131415/status\toffline') and len(configs) == 2
      and '192.0.2.11' in configs[1], 'Neue Broker-Daten: alter Client meldet offline, wird gestoppt, neuer startet')
sys.exit(0 if ok else 1)
