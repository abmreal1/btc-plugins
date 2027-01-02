#!/usr/bin/env python3
"""Writes Assets/catalog.json, the settings Vyno Snap may use. Usage: make_catalog.py <folder of exported .json files> <build folder>"""
import json, subprocess, sys
from pathlib import Path
WHAT = {'Royal Q': '12-band EQ. Use it for any equaliser. Each band in use needs its On set to 1',
 'Lullaby Comp': 'Transparent vocal and bus compressor with a limiter. Threshold 0 means off',
 'Royal Limiter': 'Gate, compressor, saturation and limiter in one. Good for limiters, gates and FL-style compressors',
 'Lullaby DeEsser': 'De-esser. Threshold 0 means off', 'Alien Max': 'Three-band compressor with a master maximizer. Use it for multiband dynamics',
 'Alien Chorus': 'Chorus with three LFOs', 'Alien Flange': 'Flanger and phaser-like effects', 'Alien Stereo': 'Stereo width, pan and offset',
 'Phantom Hall': 'Reverb', 'Phantom Echo': 'Delay and echo', 'Salt Shaker': 'One-knob maximizer with four flavours',
 'Double Pinch': 'Four-voice vocal doubler: delay, detune and pan per voice', 'Pepper Crack': 'Harmonic exciter',
 'Slow Cure': 'Optical levelling compressor, fast type. Peak Reduction works like threshold: higher is more', 'Crown Opto': 'Optical levelling compressor, slow tube type. Peak Reduction works like threshold: higher is more',
 'Crown G1': 'Precise compressor and expander with threshold, ratio, attack, release and makeup'}
old, build = Path(sys.argv[1]), Path(sys.argv[2]); out = []
for f in sorted(old.glob('*.json')): out.append(json.loads(f.read_text()))
for t in ('SaltShaker', 'DoublePinch', 'PepperCrack', 'SlowCure', 'CrownOpto', 'CrownG1'):
    out.append(json.loads(subprocess.run([build / f'test_{t}_artefacts/Release/test_{t}', '--dump'], check=True, capture_output=True, text=True).stdout))
out = [{'name': p['name'], 'what': WHAT[p['name']], 'params': p['params']} for p in out if p['name'] in WHAT]
assert len(out) == len(WHAT)
Path(__file__).resolve().parent.parent.joinpath('Assets/catalog.json').write_text(json.dumps({'plugins': out}, separators=(',', ':')) + '\n'); print(len(out), 'plugins')
