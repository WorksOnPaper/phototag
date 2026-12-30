#!/usr/bin/env python3
"""model-160.json/.npz (all 184 tags) + thresholds.csv -> TAGMODEL.BIN for the card, with only the tags that are on

    make_model.py OUT.BIN            English names
    make_model.py OUT.BIN names.json names in another language, {"sky": "Himmel", ...}; also writes TAGNAMES.TXT beside OUT.BIN
    make_model.py OUT.BIN all        all 184 tags, none of them ever set: for evaluation, where only the scores matter
"""
import csv, json, os, subprocess, sys, tempfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))

def make(out, how='en'):
    j = json.load(open(f'{HERE}/model-160.json')); m = dict(np.load(f'{HERE}/model-160.npz')); T = j['tags']
    rows = list(csv.DictReader(open(f'{HERE}/thresholds.csv'))); assert [r['tag'] for r in rows] == T
    k = [i for i, r in enumerate(rows) if how == 'all' or r['on'] == '1']; fc = j['topology'][-1]['i']
    for a in 'wsb': m[f'{a}{fc}'] = m[f'{a}{fc}'][k]
    m['thr'] = np.array([2. if how == 'all' else float(rows[i]['threshold']) for i in k]); names = [T[i] for i in k]
    if how.endswith('.json'):
        other = json.load(open(how, encoding='utf-8'))
        open(os.path.join(os.path.dirname(os.path.abspath(out)), 'TAGNAMES.TXT'), 'w', encoding='utf-8').write(''.join(f'{other[n]} = {n}\n' for n in names))
        names = [other[n] for n in names]
    with tempfile.TemporaryDirectory() as d:
        json.dump({**j, 'tags': names}, open(d + '/model.json', 'w')); np.savez(d + '/model-int8.npz', **m)
        subprocess.run([sys.executable, f'{HERE}/convert.py', d, out], check=True)
    return names

if __name__ == '__main__':
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    print(len(make(*sys.argv[1:])), 'tags')
