#!/usr/bin/env python3
"""Checks the firmware translations (display + Home Assistant names).

Keys are the German texts in T("...") and N_("...") in main/*.c. Every table main/lang_<code>.c must
  - translate every key (missing = error),
  - keep the printf conversions of the key in the same order (%d, %s, %.0f ...),
  - use ASCII only for keys shown on the display (ui_hub.c): the built-in font has no umlauts.
Entries that no code uses any more are reported as warnings.

  python3 tools/check_i18n.py          check
  python3 tools/check_i18n.py --keys   print all keys (to start a new table)
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIT = r'"((?:[^"\\]|\\.)*)"'
KEY_RE = re.compile(r'\b(?:T|N_)\(\s*' + LIT + r'\s*\)')
PAIR_RE = re.compile(r'\{\s*' + LIT + r'\s*,\s*' + LIT + r'\s*\}')
CONV_RE = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t)?[diouxXfFeEgGcsp]')
DISPLAY_FILES = {'ui_hub.c'}


def convs(s):
    return CONV_RE.findall(s.replace('%%', ''))


def non_ascii(s):
    return any(ord(c) > 127 for c in s) or re.search(r'\\x[89a-fA-F][0-9a-fA-F]', s)


def main():
    keys = {}   # key -> set of files
    for f in sorted(glob.glob(os.path.join(ROOT, 'main', '*.c'))):
        name = os.path.basename(f)
        if name.startswith('lang'):
            continue
        for k in KEY_RE.findall(open(f, encoding='utf-8').read()):
            if k:
                keys.setdefault(k, set()).add(name)
    if '--keys' in sys.argv:
        for k in sorted(keys):
            print('    {"%s", "%s"},' % (k, k))
        return 0
    errors, warns = [], []
    tables = sorted(glob.glob(os.path.join(ROOT, 'main', 'lang_*.c')))
    if not tables:
        errors.append('no table main/lang_<code>.c')
    for t in tables:
        tn = os.path.basename(t)
        pairs = PAIR_RE.findall(open(t, encoding='utf-8').read())
        tab = {}
        for de, tr in pairs:
            if de in tab:
                errors.append(f'{tn}: "{de}" twice')
            tab[de] = tr
        for k, files in sorted(keys.items()):
            if k not in tab:
                errors.append(f'{tn}: missing "{k}" ({", ".join(sorted(files))})')
                continue
            if convs(k) != convs(tab[k]):
                errors.append(f'{tn}: conversions differ in "{k}": {convs(k)} vs {convs(tab[k])}')
            if files & DISPLAY_FILES and non_ascii(tab[k]):
                errors.append(f'{tn}: display text must be ASCII: "{tab[k]}"')
        for de in tab:
            if de not in keys:
                warns.append(f'{tn}: unused "{de}"')
        print(f'{tn}: {len(tab)} entries, {len(keys)} keys')
    for w in warns:
        print('warning:', w)
    for e in errors:
        print('ERROR:', e)
    if errors:
        print(f'check_i18n: {len(errors)} error(s)')
        return 1
    print('check_i18n: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
