#!/usr/bin/env python3
"""Compares the MQTT output of tools/test_mqtt_ha.c in German and in English (since 1.13.0).

The language may only change names and texts: topics, unique_ids, device ids, classes and templates must stay
the same, otherwise Home Assistant would create new entities after switching. English names must not contain German.
  python3 tools/check_mqtt_ha_lang.py out_de.txt out_en.txt
"""
import json
import re
import sys

GERMAN = re.compile(r'[äöüÄÖÜß]|\b(Napf|Klappe|Gewicht|heute|Mahlzeit|Tier|Kater|Katze|kastriert|Gabe|Ziel|links|rechts|keine|Jahre|Alter)\b')
TEXT_KEYS = {'name'}


def configs(path):
    out = {}
    for line in open(path, encoding='utf-8'):
        f = line.rstrip('\n').split('\t')   # PUB <topic> <payload> <retain>
        if len(f) >= 3 and f[0] == 'PUB' and f[1].endswith('/config') and f[2].startswith('{'):
            out[f[1]] = json.loads(f[2])
    return out


def strip(c):
    c = dict(c)
    c.pop('name', None)
    c.pop('unit_of_measurement', None)
    dv = dict(c.get('device', {}))
    dv.pop('name', None)
    dv.pop('model', None)
    c['device'] = dv
    return c


def main(de_path, en_path):
    de, en = configs(de_path), configs(en_path)
    errs = []
    if not de:
        errs.append('no discovery messages found (output format changed?)')
    if set(de) != set(en):
        errs.append(f'topics differ: {sorted(set(de) ^ set(en))}')
    for t in sorted(set(de) & set(en)):
        if strip(de[t]) != strip(en[t]):
            errs.append(f'{t}: more than names changed')
        for txt in (en[t].get('name', ''), en[t].get('device', {}).get('model', ''), en[t].get('unit_of_measurement') or ''):
            if GERMAN.search(txt):
                errs.append(f'{t}: German in English output: "{txt}"')
    for line in open(en_path, encoding='utf-8'):
        m = re.search(r'"profile":"([^"]*)"', line)
        if m and GERMAN.search(m.group(1)):
            errs.append(f'German profile text: "{m.group(1)}"')
    for e in errs:
        print('FEHL', e)
    print(('OK  ' if not errs else 'FEHL') + f' Sprache: {len(de)} Discovery-Nachrichten, Englisch ändert nur Namen')
    return 1 if errs else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1], sys.argv[2]))
