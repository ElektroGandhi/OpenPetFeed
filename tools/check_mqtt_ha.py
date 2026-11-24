"""Prüft die Ausgabe von tools/test_mqtt_ha.c: Discovery-JSON gültig, Pflichtfelder vorhanden,
Vorlagen (Jinja2 wie in Home Assistant) liefern auf dem Zustand die erwarteten Werte, Befehle aus
Home Assistant werden streng geprüft, Mahlzeit-Meldungen nur für echte Mahlzeiten, Neustart des Clients."""
import json, sys
from jinja2 import Template

lines = open(sys.argv[1]).read().splitlines()
def val(tag):
    return json.loads(next(l.split('\t', 1)[1] for l in lines if l.startswith(tag + '\t')))
state, state_nm = val('STATE'), val('STATE_NO_MEAL')
expect = {'weight_l': '42.4', 'weight_r': '0', 'battery': '5.6', 'last_meal': '6.3', 'last_meal_secs': '74',
          'last_meal_time': '2026-11-18T11:06:40+00:00', 'lid': 'ON', 'cat': 'ON', 'online': 'ON', 'target_l': '40', 'target_r': '35'}
ok = True
def check(c, msg):
    global ok
    print(('OK   ' if c else 'FEHL ') + msg)
    ok &= bool(c)
check(not any(l.startswith('FEHLER') for l in lines), 'kein Publish ohne gültigen Client')
disc = [l.split('\t') for l in lines if l.startswith('PUB') and l.split('\t')[1].startswith('homeassistant/')]
check(len(disc) == 12, f'{len(disc)} Discovery-Nachrichten (erwartet 12), alle retained: {all(d[3] == "1" for d in disc)}')
for _, topic, payload, retain in disc:
    obj = topic.split('/')[3]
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
check(cmds == ['zero dev=-1 which=3', 'target dev=-1 bowl=0 grams=45.0', 'target dev=-1 bowl=1 grams=30.5'],
      f'Befehle aus HA: {cmds} (ungültige Werte, fremdes Gerät, falscher Tara-Inhalt abgelehnt)')
check(any(l.startswith('SUB\topencatfeed/131415/cmd/#') for l in lines), 'Befehls-Topic abonniert')
check(any(l.startswith('PUB\topencatfeed/131415/status\tonline\t1') for l in lines), 'Status online (retained), LWT offline')
meals = [json.loads(l.split('\t')[2]) for l in lines if l.startswith('PUB\topencatfeed/131415/meal\t')]
want = [(10.1, 8.6, 1.5, 95, '0102030405060f'), (1.0, 1.0, 0, 40, None), (6.0, 6.0, 0, 50, None)]
got = [(m['eaten_g'], m['eaten_l'], m['eaten_r'], m['secs'], m.get('chip')) for m in meals]
check(got == want, f'Mahlzeit-Meldungen: {got} (nur echte Mahlzeiten wie in der Statistik: Nettogewicht nach Tara, '
                   'große Schale = eine Schale, Chip; nicht Nachfüllen/Schnuppern/Alt-Eintrag)')
i_stop = next((i for i, l in enumerate(lines) if l == 'STOP'), -1)
configs = [l for l in lines if l.startswith('CONFIG')]
check(i_stop > 0 and lines[i_stop - 1].startswith('PUB\topencatfeed/131415/status\toffline') and len(configs) == 2
      and '192.0.2.11' in configs[1], 'Neue Broker-Daten: alter Client meldet offline, wird gestoppt, neuer startet')
sys.exit(0 if ok else 1)
