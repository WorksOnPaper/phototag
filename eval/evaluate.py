#!/usr/bin/env python3
"""The model on one's own photos, run by the camera's own code (integers only, from the same 160 x 120 thumbnails)

    evaluate.py            how good the tags of model/ are now
    evaluate.py --fit      fits thresholds to the marks, shows what that gives on photos held out,
                           and writes out/eval/thresholds.csv for a look; copy it to model/ if it's better

Reads data/private: marks/marks.json with photos/ and thumbs/ (from tools/tag-check), cats/*.jpg (from tools/photo-pick).
"""
import csv, glob, json, os, subprocess, sys
import numpy as np
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R); sys.path.insert(0, 'model')
from make_model import make
O = 'out/eval'; D = 'data/private'; os.makedirs(O, exist_ok=True)
if not os.path.exists(D + '/marks/marks.json'): sys.exit('no photos in data/private; see docs/NOTES.md')
subprocess.run(f'gcc -O2 -Wall -Imodules/phototag -o {O}/run eval/run.c modules/phototag/tagnet.c modules/phototag/cr2pic.c -lm', shell=True, check=True)
make(O + '/ALL.BIN', 'all')
T = json.load(open('model/model-160.json'))['tags']; I = {t: i for i, t in enumerate(T)}; K = len(T)
rows = list(csv.DictReader(open('model/thresholds.csv'))); rep = list(csv.DictReader(open('model/report-160.csv')))
on = np.array([r['on'] == '1' for r in rows]); now = np.array([float(r['threshold'] or 2) for r in rows])
base = np.where(on, [float(r['threshold']) for r in rep], 2.); base[I['cat']] = .45       # .45: chosen on photos of the cat

def scores(lines, name):
    open(f'{O}/{name}.txt', 'w').write(''.join(lines))
    subprocess.run([f'{O}/run', O + '/ALL.BIN', f'{O}/{name}.out', f'{O}/{name}.txt'], check=True)
    return 1 / (1 + np.exp(-np.fromfile(f'{O}/{name}.out', np.int32).reshape(-1, K) / 4096))

P = json.load(open(D + '/marks/marks.json'))['photos']; N = len(P)
S = scores([f"{p['turn']} {D}/marks/{p['thumb']}\n" for p in P], 'marks')
M = np.full((N, K), 9, np.int8)                             # 1 right, 0 wrong, -1 unsure, 9 not judged
for i, p in enumerate(P):
    for key, v in (('tags', 1), ('missing', 1), ('wrong', 0), ('unsure', -1)):
        for t in p[key]:
            if t in I: M[i, I[t]] = v

def tags(s, thr): return [k for k in np.argsort(-s) if s[k] >= thr[k]][:12]
def count(sel, thr):
    m = [M[i, k] for i in sel for k in tags(S[i], thr)]; return np.array([m.count(1), m.count(0), m.count(9)])
def show(n, x): print(f'{n:36} right {x[0]:4}  wrong {x[1]:3}  not judged {x[2]:3}  precision {x[0] / (x[0] + x[1]):.3f}')
def fit(sel, w=1.):
    """raises the threshold of a tag that is wrong at least twice, where that costs fewer right ones than it saves wrong ones"""
    thr = base.copy()
    for k in np.flatnonzero(on):
        i = [a for a in sel if S[a, k] >= base[k] and M[a, k] in (0, 1)]; s = S[i, k]; y = M[i, k]; bad = (y == 0).sum()
        if bad < 2 or (y == 1).mean() >= .85: continue
        c = [base[k]] + [x + .005 for x in s[y == 0]]
        v = [((s >= t) & (y == 1)).sum() - w * ((s >= t) & (y == 0)).sum() for t in c]
        thr[k] = max(base[k], min(t for t, q in zip(c, v) if q == max(v))) if max(v) > 0 else min(.97, s[y == 0].max() + .03)
    return thr

A = list(range(N)); print(f'{on.sum()} tags on, {N} marked photos'); show('as in model/thresholds.csv', count(A, now))
cats = sorted(glob.glob(D + '/cats/*.jpg'))
if cats:
    os.makedirs(O + '/raw', exist_ok=True); L = []
    for i, f in enumerate(cats):
        np.asarray(Image.open(f).convert('RGB').resize((160, 160), Image.BILINEAR, reducing_gap=3)).tofile(f'{O}/raw/{i}.raw'); L.append(f'0 {O}/raw/{i}.raw\n')
    c = scores(L, 'cats')[:, I['cat']] >= now[I['cat']]; held = np.arange(len(cats)) // 6 % 3 == 2      # training never saw these
    print(f"cat: {c[held].sum()} of {held.sum()} on photos kept from training, {c[~held].sum()} of {(~held).sum()} on the others; "
          f"cats where there are none: {((S[:, I['cat']] >= now[I['cat']]) & (M[:, I['cat']] != 1)).sum()} of {N}")
if '--fit' in sys.argv:
    show('thresholds of the report', count(A, base)); thr = fit(A); show('fitted, on the same photos', count(A, thr)); e = 0
    for f in range(0, N, 13): te = A[f:f + 13]; e = e + count(te, fit([a for a in A if a not in te]))
    show('fitted, on photos held out', e)
    for k in np.flatnonzero(np.abs(thr - now) > 1e-3): print(f'  {T[k]:16} {now[k]:.3f} -> {thr[k]:.3f}')
    with open(O + '/thresholds.csv', 'w') as f:
        f.write('tag,on,threshold\n' + ''.join(f'{t},1,{thr[i]:.4f}\n' if on[i] else f'{t},0,\n' for i, t in enumerate(T)))
