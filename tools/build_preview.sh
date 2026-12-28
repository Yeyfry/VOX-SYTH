#!/bin/bash
# Compila el motor a WebAssembly y arma la página de prueba en preview/dist.  Necesita: pip install ziglang
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=preview/dist; mkdir -p "$OUT"
EXPORTS=$(grep -oP '^API [a-z]+\*? \K\w+' preview/src/engine.cpp | sed 's/^/-Wl,--export=/')
python3 -m ziglang c++ -target wasm32-wasi -mexec-model=reactor -std=c++20 -O3 -msimd128 -fno-exceptions -fno-rtti -fno-math-errno -fvisibility=hidden -s $EXPORTS \
  preview/src/engine.cpp src/dsp/{ChordAnalyzer,Chords,Engine,FormantGlue,RobotVocoder,VoiceEngine}.cpp -o /tmp/engine.wasm
cp resources/{bg_a,bg_b,mode_a,mode_b}.jpg preview/src/{beat,voz}.wav "$OUT/"
python3 - <<'P'
import base64, pathlib, re
r = pathlib.Path('.')
def load(m):
    n = m.group(1)
    if n.endswith('.js'): return (r/'preview/src'/n).read_text(encoding='utf-8')
    return base64.b64encode((pathlib.Path('/tmp')/n if n.endswith('.wasm') else r/'resources'/n).read_bytes()).decode()
html = re.sub(r'\{\{([\w.-]+)\}\}', load, (r/'preview/src/template.html').read_text(encoding='utf-8'))
(r/'preview/dist/index.html').write_text(html, encoding='utf-8'); print(len(html)//1024, 'KB')
P
