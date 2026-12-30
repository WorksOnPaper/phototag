#!/usr/bin/env python3
"""Puts the two pages together, each one file that works offline: out/tag-check.html and out/photo-pick.html

photo-pick carries libheif-js 1.23.7 (LGPL-3.0), tools/photo-pick/libheif.js. To use another one, replace that file.
"""
import json, os
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); os.makedirs('out', exist_ok=True)
rd = lambda f: open(f, encoding='utf-8').read()
def one(s, a, b): assert s.count(a) == 1, a; return s.replace(a, b)
open('out/tag-check.html', 'w', encoding='utf-8').write(one(rd('tools/tag-check/src.html'), '/*NAMES*/', json.dumps(json.load(open('model/model-160.json'))['tags'])))
s = one(rd('tools/photo-pick/src.html'), '/*WORKER*/', rd('tools/photo-pick/worker.js'))
open('out/photo-pick.html', 'w', encoding='utf-8').write(one(s, '/*HEIF*/', rd('tools/photo-pick/libheif.js')))
