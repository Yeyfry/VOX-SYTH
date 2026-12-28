{
'use strict';
const $ = i => document.getElementById(i), cv = $('c'), g = cv.getContext('2d'), W = 1344, H = 756, TAU = Math.PI * 2;
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));

/* ---------- Parámetros: los mismos id, rangos y valores de fábrica que el plugin */
const SPEC = [
  { t: 'INPUT', u: 'dB', a: -24, b: 24, d: 0 }, { t: 'OUTPUT', u: 'dB', a: -24, b: 24, d: 0 }, { t: 'ROBOT / MIX', u: '%', a: 0, b: 100, d: 75 },
  { t: 'FORMANT / TONE', u: 'f', a: -100, b: 100, d: 0 }, { t: 'HARMONY / GLUE', u: '%', a: 0, b: 100, d: 45 }, { t: 'MODE', n: ['TALK', 'GLASS', 'THICK'], a: 0, b: 2, d: 2 },
  { t: 'VOICES', n: ['1', '2', '3', '4'], a: 1, b: 4, d: 2 }, { t: 'CHORUS', n: ['Off', 'On'], a: 0, b: 1, d: 1 }, { t: '+OCTAVE', n: ['Off', 'On'], a: 0, b: 1, d: 0 },
  { t: '+HARMONY', n: ['Off', 'On'], a: 0, b: 1, d: 1 }, { t: 'FOLLOW VOICE', n: ['Off', 'On'], a: 0, b: 1, d: 1 }, { t: 'VIEW', n: ['A', 'B'], a: 0, b: 1, d: 0 }, { t: 'BYPASS', n: ['Off', 'On'], a: 0, b: 1, d: 0 }];
const INPUT = 0, OUTPUT = 1, MIX = 2, FORMANT = 3, GLUE = 4, MODE = 5, VOICES = 6, CHORUS = 7, OCTAVE = 8, HARMONY = 9, FOLLOW = 10, VIEW = 11, BYPASS = 12;
let P = SPEC.map(s => s.d);
const text = i => { const s = SPEC[i], v = P[i]; return s.n ? s.n[v - s.a] : s.u === 'dB' ? (v >= 0 ? '+' : '') + v.toFixed(1) + ' dB' : s.u === 'f' ? (Math.abs(v) < .5 ? '0' : (v < 0 ? 'DARK ' : 'BRIGHT ') + Math.round(Math.abs(v))) : Math.round(v) + ' %'; };
const SOUNDS = [['Headquarters', 75, 0, 45, 2, 2, 1, 0, 1], ['Clear Talk Lead', 100, 10, 30, 0, 1, 0, 0, 0], ['Warm Talkbox', 90, -15, 55, 0, 2, 1, 0, 0], ['Glass Choir', 85, 25, 40, 1, 4, 1, 1, 1], ['Thick Hook', 80, -5, 80, 2, 4, 1, 1, 1],
  ['Dark Robot', 100, -55, 70, 2, 3, 0, 1, 0], ['Air Under The Voice', 35, 30, 35, 1, 3, 1, 0, 1], ['Doubler', 25, 0, 20, 0, 2, 1, 0, 0], ['Wide Stack', 60, 10, 60, 1, 4, 1, 1, 1]];

/* ---------- Acordes */
const SHARP = 'C C# D D# E F F# G G# A A# B'.split(' '), FLAT = 'C Db D Eb E F Gb G Ab A Bb B'.split(' '), IV = [[0, 4, 7], [0, 3, 7], [0, 4, 7, 10], [0, 4, 7, 11], [0, 3, 7, 10]], SUF = ['', 'm', '7', 'maj7', 'm7'];
const factory = () => ({ key: 0, minor: 1, bpm: 128, anchor: 0, conf: 1, src: 0, seg: [[0, 4, 4], [8, 3, 4], [5, 4, 4], [7, 2, 4]] });
let S = factory();
const names = () => [5, 10, 3, 8, 1].includes(S.minor ? (S.key + 3) % 12 : S.key) ? FLAT : SHARP;
const pitch = (n, pretty) => { const s = names()[((n % 12) + 12) % 12]; return pretty && s.length === 2 && s[1] === 'b' ? s[0] + '♭' : s; };
const chord = (s, pretty) => pitch(s[0], pretty) + SUF[s[1]], voicing = s => IV[s[1]].map(i => (s[0] >= 5 ? 36 : 48) + s[0] + i);
/* Cada nota del acorde sube una tercera de letra: en A7 la tercera es C#, no Db. C3 = paso 21 */
const staff = s => { const v = voicing(s), l0 = (pitch(s[0]).charCodeAt(0) - 60) % 7, b = (Math.floor(v[0] / 12) - 1) * 7 + l0; return v.map((m, i) => { const st = b + 2 * i, o = Math.floor(st / 7), l = st % 7, a = m - ((o + 1) * 12 + [0, 2, 4, 5, 7, 9, 11][l]); return { st, name: Math.abs(a) > 1 ? pitch(m) + (Math.floor(m / 12) - 1) : 'CDEFGAB'[l] + (a > 0 ? '#' : a < 0 ? 'b' : '') + o }; }); };

/* ---------- Audio: el motor del plugin (WebAssembly) dentro de un AudioWorklet */
const bytes = Uint8Array.from(atob($('wasm').textContent), c => c.charCodeAt(0));
const BOOT = `const WASI={wasi_snapshot_preview1:{fd_close:()=>0,fd_seek:()=>0,fd_write:()=>0}};
class Core{constructor(b,sr){const x=this.x=new WebAssembly.Instance(new WebAssembly.Module(b),WASI).exports;x._initialize();x.init(sr);this.sr=sr;this.play=null;this.hold=0;this.I=[];this.O=[];this.k=0;}
 msg(m){const x=this.x;if(m.p)m.p.forEach((v,i)=>x.set(i,v));if(m.s){m.s.seg.forEach((q,i)=>x.segment(i,q[0],q[1],q[2]));x.progression(m.s.seg.length,m.s.bpm,m.s.anchor);}if('play'in m)this.play=m.play;if('hold'in m)x.hold(m.hold);}
 run(L,R,ol,or,t){const x=this.x,n=ol.length,M=x.memory.buffer,f=i=>new Float32Array(M,x.channel(i),n),a=f(0),b=f(1);if(L){a.set(L);b.set(R||L);}else{a.fill(0);b.fill(0);}
  const p=this.play,on=p&&t>=p.t0;x.process(n,on?1:0,on?((t-p.t0)%p.len)*p.bpm/60:0,p?p.bpm:0);const c=f(2),d=f(3);ol.set(c);if(or)or.set(d);
  for(let i=0;i<n;i++){this.I.push(L?(L[i]+(R||L)[i])/2:0);this.O.push((c[i]+d[i])/2);}
  this.mi=Math.max(this.mi||0,x.meter(0));this.mo=Math.max(this.mo||0,x.meter(1));
  if(this.I.length>=1024){const m={i:Float32Array.from(this.I),o:Float32Array.from(this.O),mi:this.mi,mo:this.mo,seg:x.meter(2),ph:x.meter(3),lo:x.meter(4),mid:x.meter(5),hi:x.meter(6),on:!!on};this.I=[];this.O=[];this.mi=this.mo=0;return m;}return null;}}`;
const WORKLET = BOOT + `registerProcessor('vox',class extends AudioWorkletProcessor{constructor(o){super();this.c=new Core(o.processorOptions.b,sampleRate);this.port.onmessage=e=>this.c.msg(e.data);}
 process(i,o){const m=this.c.run(i[0][0],i[0][1],o[0][0],o[0][1],currentTime);if(m)this.port.postMessage(m,[m.i.buffer,m.o.buffer]);return true;}});`;
const ANALYST = BOOT.split('\n')[0] + `onmessage=e=>{const x=new WebAssembly.Instance(new WebAssembly.Module(e.data.b),WASI).exports;x._initialize();const d=e.data.x,p=x.room_for(d.length);new Float32Array(x.memory.buffer,p,d.length).set(d);const n=x.analyse(p,d.length,e.data.sr),r={n,bpm:x.answer(0,0),key:x.answer(1,0),minor:x.answer(2,0),first:x.answer(3,0),conf:x.answer(4,0),seg:[]};for(let i=0;i<n;i++)r.seg.push([x.answer(5,i),x.answer(6,i),x.answer(7,i)]);postMessage(r);};`;
const url = s => URL.createObjectURL(new Blob([s], { type: 'text/javascript' }));

let ctx, node, voiceGain, beatGain, src = [], playing = false, busy = false, t0 = 0, len = 0, held = 0;
let voice = null, beat = null, demoV = true, demoB = true, outline = null, analysed = false, state = '';
const status = t => { $('status').textContent = t; };
const send = m => { if (node) node.port ? node.port.postMessage(m) : node.core.msg(m); };
const push = () => send({ p: P }), pushS = () => send({ s: S });

async function engine() {
  if (ctx) return;
  const AC = window.AudioContext || window.webkitAudioContext;
  let c; try { c = new AC({ sampleRate: 48000 }); } catch (_) { c = new AC(); }
  try {
    await c.audioWorklet.addModule(url(WORKLET));
    node = new AudioWorkletNode(c, 'vox', { outputChannelCount: [2], processorOptions: { b: bytes } });
    node.port.onmessage = e => feed(e.data);
  } catch (_) {                                            // navegadores sin AudioWorklet
    const Core = new Function(BOOT + ';return Core')();
    node = c.createScriptProcessor(512, 2, 2); node.core = new Core(bytes, c.sampleRate);
    node.onaudioprocess = e => { const i = e.inputBuffer, o = e.outputBuffer, m = node.core.run(i.getChannelData(0), i.getChannelData(1), o.getChannelData(0), o.getChannelData(1), e.playbackTime); if (m) feed(m); };
    node = Object.assign(node, { port: null });
  }
  voiceGain = c.createGain(); beatGain = c.createGain(); const lim = c.createDynamicsCompressor(); lim.threshold.value = -3; lim.ratio.value = 12; lim.attack.value = .002; lim.release.value = .12;
  voiceGain.connect(node); node.connect(lim); beatGain.connect(lim); lim.connect(c.destination);
  ctx = c; volume(); push(); pushS();
}
const volume = () => { if (beatGain) beatGain.gain.setTargetAtTime(Math.pow($('vol').value / 100, 1.6) * 1.1, ctx.currentTime, .02); };
const fetchAudio = async f => ctx.decodeAudioData(await (await fetch(f)).arrayBuffer());
const mono = b => { const o = new Float32Array(b.length), n = b.numberOfChannels; for (let c = 0; c < n; c++) { const d = b.getChannelData(c); for (let i = 0; i < o.length; i++) o[i] += d[i] / n; } return o; };

/** Pone voz y beat en dos pistas del mismo largo, para que el bucle no se descuadre. */
function fit(b, L, tile) {
  const o = ctx.createBuffer(Math.min(2, b.numberOfChannels), L, ctx.sampleRate);
  for (let c = 0; c < o.numberOfChannels; c++) { const d = b.getChannelData(c), t = o.getChannelData(c); for (let p = 0; p < L; p += b.length) { t.set(d.subarray(0, Math.min(b.length, L - p)), p); if (!tile) break; } }
  return o;
}
function start() {
  stop(true);
  let L = beat.length;
  if (demoV && !demoB) L = beat.length; else if (voice.length > L) L = demoB ? Math.ceil(voice.length / beat.length) * beat.length : voice.length;
  t0 = ctx.currentTime + .08; len = L / ctx.sampleRate;
  [[voice, voiceGain, demoV], [beat, beatGain, demoB]].forEach(([b, to, tile]) => { const s = ctx.createBufferSource(); s.buffer = fit(b, L, tile); s.loop = true; s.connect(to); s.start(t0); src.push(s); });
  send({ play: { t0, len, bpm: S.bpm || 120 }, hold: held }); playing = true; $('play').textContent = '■ Parar';
}
function stop(quiet) { src.forEach(s => { try { s.stop(); } catch (_) { } s.disconnect(); }); src = []; if (!quiet) { playing = false; send({ play: null }); $('play').textContent = '▶ Escuchar'; } }
const replan = () => { if (playing) send({ play: { t0, len, bpm: S.bpm || 120 } }); };

function analyse() {
  if (!beat) return Promise.resolve();
  state = 'ANALYZING...'; dirty = true;
  const x = mono(beat), w = Overview(x);
  return new Promise(done => {
    let k; try { k = new Worker(url(ANALYST)); } catch (_) { state = ''; status('Este navegador no deja analizar en segundo plano.'); return done(); }
    k.onerror = () => { state = ''; status('No se pudo analizar el beat en este navegador.'); done(); };
    k.onmessage = e => {
      const r = e.data; k.terminate(); state = ''; dirty = true;
      if (!r.n) { say('NO CHORDS FOUND', 180); status('No encontré acordes claros en ese audio.'); return done(); }
      S = { key: r.key, minor: r.minor, bpm: r.bpm, anchor: r.first * r.bpm / 60, conf: r.conf, src: 1, seg: r.seg }; held = 0; analysed = true; outline = w(r);
      pushS(); replan(); status('Acordes: ' + S.seg.map(s => chord(s)).join(' → ') + ' · ' + pitch(S.key) + (S.minor ? 'm' : '') + ' · ' + Math.round(S.bpm) + ' BPM. Si uno no es, clic derecho sobre él (o déjalo pulsado).');
      done();
    };
    k.postMessage({ b: bytes, x, sr: beat.sampleRate });
  });
}
const Overview = x => r => { const sr = beat.sampleRate, n = Math.min(x.length, Math.floor(r.seg.reduce((a, s) => a + s[2], 0) * 60 / r.bpm * sr)), a = Math.max(0, Math.floor(r.first * sr)), o = []; let top = 1e-6; for (let c = 0; c < 450; c++) { let m = 0; for (let i = a + Math.floor(n * c / 450), e = a + Math.floor(n * (c + 1) / 450); i < e; i++) m = Math.max(m, Math.abs(x[i % x.length])); o.push(m); top = Math.max(top, m); } return o.map(v => v / top); };

async function ready() {
  await engine(); if (ctx.state !== 'running') await ctx.resume();
  if (!voice || !beat) { status('Cargando la voz y el beat de muestra…'); [voice, beat] = await Promise.all([voice || fetchAudio('voz.wav'), beat || fetchAudio('beat.wav')]); }
  if (!analysed) { status('Analizando los acordes del beat…'); await analyse(); analysed = true; }
}
async function guarded(f) { if (busy) return; busy = true; try { await f(); } catch (e) { console.error(e); status('No se pudo abrir ese audio. Prueba con un WAV o un MP3.'); state = ''; dirty = true; } busy = false; }
$('play').onclick = () => guarded(async () => { if (playing) return stop(); await ready(); start(); });
$('orig').onclick = () => { P[BYPASS] = P[BYPASS] ? 0 : 1; push(); dirty = true; bypassButton(); };
const bypassButton = () => { $('orig').setAttribute('aria-pressed', !!P[BYPASS]); $('orig').textContent = P[BYPASS] ? 'Volver al robot' : 'Oír voz original'; };
$('vol').oninput = volume; $('bv').onclick = () => $('fv').click(); $('bb').onclick = () => $('fb').click();
const load = (file, isBeat) => guarded(async () => {
  await engine(); await ctx.resume(); status('Abriendo ' + file.name + '…');
  const b = await ctx.decodeAudioData(await file.arrayBuffer());
  if (b.duration > 480) return status('Ese audio dura más de 8 minutos. Prueba con uno más corto.');
  if (isBeat) { beat = b; demoB = false; outline = null; if (demoV && !voice) voice = await fetchAudio('voz.wav'); await analyse(); analysed = true; }
  else { voice = b; demoV = false; await ready(); status('Tu voz está puesta. Mueve ROBOT / MIX y prueba los tres modos.'); }
  start();
});
$('fv').onchange = e => { if (e.target.files[0]) load(e.target.files[0], false); e.target.value = ''; };
$('fb').onchange = e => { if (e.target.files[0]) load(e.target.files[0], true); e.target.value = ''; };
let drop = false;
addEventListener('dragover', e => { e.preventDefault(); if (!drop) { drop = true; dirty = true; } }); addEventListener('dragleave', e => { if (!e.relatedTarget) { drop = false; dirty = true; } });
addEventListener('drop', e => { e.preventDefault(); drop = false; dirty = true; const f = e.dataTransfer.files[0]; if (f) load(f, true); });

/* ---------- Datos de la pantalla */
const COLS = 900, PTS = 226, N = 4096; let colI = new Float32Array(COLS * 2), colO = new Float32Array(COLS * 2), head = 0, pend = [[], []], hist = [new Float32Array(N), new Float32Array(N)], spec = [new Float32Array(PTS).fill(-90), new Float32Array(PTS).fill(-90)];
let T = { seg: 0, ph: 0, lo: 0, mid: 0, hi: 0, on: false }, lvl = [0, 0], hold = [0, 0], holdT = [0, 0], peak = [0, 0], loud = 0, fresh = false, dirty = true;
function feed(m) {
  T = m; peak[0] = Math.max(peak[0], m.mi); peak[1] = Math.max(peak[1], m.mo); fresh = true;
  const per = Math.max(1, Math.floor(ctx.sampleRate * 2.4 / COLS));
  [m.i, m.o].forEach((d, k) => { const h = hist[k]; h.copyWithin(0, d.length); h.set(d, N - d.length); for (const v of d) pend[k].push(v); });
  let a = 0; for (; a + per <= pend[0].length; a += per) { let il = 0, ih = 0, ol = 0, oh = 0; for (let i = a; i < a + per; i++) { const x = pend[0][i], y = pend[1][i]; if (x < il) il = x; if (x > ih) ih = x; if (y < ol) ol = y; if (y > oh) oh = y; } colI[head * 2] = il; colI[head * 2 + 1] = ih; colO[head * 2] = ol; colO[head * 2 + 1] = oh; head = (head + 1) % COLS; }
  pend = pend.map(p => p.slice(a));
}
const COS = Array.from({ length: N / 2 }, (_, i) => Math.cos(TAU * i / N)), SIN = Array.from({ length: N / 2 }, (_, i) => Math.sin(TAU * i / N)), re = new Float32Array(N), im = new Float32Array(N);
function fft() { for (let i = 1, j = 0; i < N; i++) { let b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { const t = re[i]; re[i] = re[j]; re[j] = t; } } for (let l = 2; l <= N; l <<= 1) for (let i = 0, h = l >> 1, s = N / l; i < N; i += l) for (let k = 0; k < h; k++) { const c = COS[k * s], d = -SIN[k * s], a = i + k, b = a + h, x = re[b] * c - im[b] * d, y = re[b] * d + im[b] * c; re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y; } }
const FR = i => 20 * Math.pow(1000, i / (PTS - 1));
function spectrum(k) {
  const h = hist[k], o = spec[k], bin = ctx.sampleRate / N, mag = i => Math.hypot(re[i], im[i]); for (let i = 0; i < N; i++) { re[i] = h[i] * (.5 - .5 * Math.cos(TAU * i / N)); im[i] = 0; } fft();
  for (let p = 0; p < PTS; p++) { const a = Math.max(1, FR(Math.max(0, p - 1)) / bin), b = Math.min(N / 2 - 1, FR(Math.min(PTS - 1, p + 1)) / bin); let m = 0; if (b - a < 2) { const c = clamp(FR(p) / bin, 1, N / 2 - 2), q = c | 0, u = c - q; m = mag(q) * (1 - u) + mag(q + 1) * u; } else for (let i = a | 0; i <= b; i++) m = Math.max(m, mag(i)); const db = Math.max(-90, 20 * Math.log10(m * 4 / N + 1e-9) + 4 * Math.log2(FR(p) / 1000) + 18); o[p] += (db > o[p] ? .55 : .16) * (db - o[p]); }
}

/* ---------- Dibujo (coordenadas de la imagen original, 1344 x 756) */
const img = {}; ['bg_a', 'bg_b', 'mode_a', 'mode_b'].forEach(n => { const i = new Image(); i.onload = () => { img[n] = i; dirty = true; }; i.src = n + '.jpg'; });
const rgba = (c, a) => `rgba(${c[0]},${c[1]},${c[2]},${a})`, PK = [232, 66, 128], HOT = [255, 70, 140];
const box = (l, t, r, b, c) => { g.fillStyle = c; g.fillRect(l, t, r - l, b - t); }, path = (l, t, r, b, q) => { g.beginPath(); g.roundRect(l, t, Math.max(0, r - l), Math.max(0, b - t), Math.max(0, q)); };
const rf = (l, t, r, b, q, c) => { path(l, t, r, b, q); g.fillStyle = c; g.fill(); }, rl = (l, t, r, b, q, w, c) => { path(l, t, r, b, q); g.strokeStyle = c; g.lineWidth = w; g.stroke(); };
const disc = (x, y, r, c) => { g.beginPath(); g.arc(x, y, r, 0, TAU); g.fillStyle = c; g.fill(); };
function write(t, x, y, s, w, c, al = 'left', glow = 0) { g.font = `${w} ${s}px Vox,Arial`; g.textAlign = al; g.textBaseline = 'alphabetic'; g.fillStyle = c; g.shadowBlur = glow ? glow * 2.2 * scale : 0; g.shadowColor = glow ? rgba(PK, 1) : 'transparent'; const b = y + s * .355; g.fillText(t, x, b); if (glow) { g.shadowBlur = 0; g.shadowColor = 'transparent'; } return g.measureText(t).width; }
const width = (t, s, w) => { g.font = `${w} ${s}px Vox,Arial`; return g.measureText(t).width; };
const DIAL = [[MIX, 265.6, 620.4, 62, 37, 60, 4.2], [FORMANT, 469.6, 620.4, 62, 37, 60, 4.2], [GLUE, 673.7, 620.4, 62, 37, 60, 4.2], [INPUT, 1151.6, 592.6, 23, 11, 21, 2.6], [OUTPUT, 1151.6, 680.4, 23, 11, 21, 2.6]], MA = [-32, 0, 29.5], VA = [-72, -26, 26, 72], MY = 630;
const mx = () => P[VIEW] ? 921.2 : 873.2, norm = i => (P[i] - SPEC[i].a) / (SPEC[i].b - SPEC[i].a);
let scale = 1, hot = null, drag = null, msg = '', msgT = 0;
const say = (t, n = 45) => { msg = t; msgT = n; dirty = true; }, page = () => Math.floor(cur() / 4), cur = () => clamp(T.on ? T.seg : held, 0, S.seg.length - 1);

function pointer(x, y, deg, a, b, w, B) { const s = Math.sin(deg * TAU / 360), c = -Math.cos(deg * TAU / 360), line = (e, k) => { g.beginPath(); g.moveTo(x + s * a, y + c * a); g.lineTo(x + s * b, y + c * b); g.lineCap = 'round'; g.lineWidth = w + e; g.strokeStyle = k; g.stroke(); }; if (B) { line(9, rgba(PK, .1)); line(5.5, rgba(PK, .18)); line(2.6, rgba(PK, .35)); } else line(1.6, 'rgba(0,0,0,.35)'); line(0, B ? '#ffb2d0' : '#f6f6f8'); }
const lamp = (x, y, r) => { for (let k = 5; k; k--) disc(x, y, r + k * 1.5, rgba(HOT, .07)); disc(x, y, r, '#ff5c9c'); disc(x - r * .15, y - r * .2, r * .5, 'rgba(255,246,250,.75)'); };
const seg16 = v => clamp(Math.ceil((20 * Math.log10(Math.max(v, 1e-9)) + 45) / 45 * 16), 0, 16);
function meterBar(x, v, h) { const n = seg16(v), t = seg16(h); for (let i = 0; i < 16; i++) { if (i >= n && !(t && i === t - 1)) continue; const y = 552.7 + (15 - i) * 9.775, c = i >= 13 ? [255, 62, 70] : i === 12 ? [255, 92, 176] : i >= 9 ? [255, 205, 76] : [74, 226, 82]; rf(x - 9.2, y - 5, x + 9.2, y + 5, 3, rgba(c, .16)); rf(x - 7.3, y - 3, x + 7.3, y + 3, 1.1, rgba(c, 1)); box(x - 5.6, y - 1.8, x + 5.6, y - .4, 'rgba(255,255,255,.38)'); } }

function draw() {
  const dpr = Math.min(2.5, devicePixelRatio || 1), w = Math.round(cv.clientWidth * dpr), h = Math.round(w * H / W); if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; }
  scale = w / W; g.setTransform(scale, 0, 0, scale, 0, 0); g.imageSmoothingQuality = 'high';
  const B = !!P[VIEW], bg = img[B ? 'bg_b' : 'bg_a'], sp = img[B ? 'mode_b' : 'mode_a']; if (!bg) { box(0, 0, W, H, '#1c1218'); return; }
  g.drawImage(bg, 0, 0, W, H); if (sp) g.drawImage(sp, P[MODE] * 208 + 2, 2, 204, 204, mx() - 51, MY - 51, 102, 102);
  if (hot && hot.k === 'analyze') rf(563, 455, 781, 491, 6, `rgba(255,246,250,${B ? .1 : .28})`); if (hot && hot.k === 'title') rf(514, 26, 832, 92, 8, 'rgba(255,246,250,.07)'); if (hot && hot.k === 'ab') rf(926, 34, 1058, 82, 8, 'rgba(255,246,250,.08)');
  pointer(mx(), MY, MA[P[MODE]], 13, 38, 5, B); DIAL.forEach(d => pointer(d[1], d[2], -150 + 300 * norm(d[0]), d[4], d[5], d[6], B));
  if (B) { pointer(817.8, 611, VA[P[VOICES] - 1], 8, 19, 2.8, B); if (P[CHORUS]) { for (let k = 4; k; k--) rf(811.4 - k * 1.6, 675.4 - k * 1.6, 824.8 + k * 1.6, 682.4 + k * 1.6, 2 + k * 1.4, rgba(HOT, .09)); rf(811.4, 675.4, 824.8, 682.4, 2, '#ff60a0'); rf(814, 677, 822.2, 680.4, 1.4, 'rgba(255,246,250,.75)'); } if (P[OCTAVE]) lamp(785, 705, 3.7); if (P[HARMONY]) lamp(785, 721, 3.7); }
  meterBar(1043.3, lvl[0], hold[0]); meterBar(1087.3, lvl[1], hold[1]); if (P[BYPASS]) write('BYPASS', 1127, 90, 12, 500, B ? '#ff85b7' : '#3c081e', 'center');
  B ? (headB(), roll()) : (headA(), graph());
  write('KEY:', 861, 198.5, 24, 400, '#bcc4cc'); write(pitch(S.key) + (S.minor ? 'm' : ''), 917, 198.5, 24, 500, '#ff85b7', 'left', 6);
  const bw = write('BPM', 1114, 198.5, 24, 400, '#bcc4cc', 'right'); write(Math.abs(S.bpm - Math.round(S.bpm)) < .06 ? Math.round(S.bpm) : S.bpm.toFixed(1), 1107 - bw, 198.5, 24, 500, '#ff85b7', 'right', 6);
  const pages = Math.ceil(S.seg.length / 4); if (pages > 1) for (let i = 0; i < pages; i++) disc(841, 198.5 + (i - (pages - 1) / 2) * 7, 2.2, i === page() ? '#ff7aaf' : 'rgba(188,196,204,.4)');
  const st = msg || state || (S.src ? S.conf < .25 ? 'CHECK CHORDS' : 'ANALYST ACTIVE' : 'DEFAULT CHORDS'), on = msg || state || S.src;
  if (on) { for (let k = 4; k; k--) disc(233, 405, 6 + k * 1.7, rgba([255, 60, 130], .07)); disc(233, 405, 6, '#ff5898'); disc(232, 403.8, 2.6, 'rgba(255,246,250,.55)'); } else disc(233, 405, 6, '#683048'); write(st, 249, 405.5, Math.min(16, 16 * 150 / width(st, 16, 400)), 400, '#c0c8d0');
  keys(); if (drop) { rf(208, 168, 1136, 433, 8, 'rgba(20,6,14,.72)'); rl(216, 176, 1128, 425, 8, 2.4, '#ff7aaf'); write('DROP YOUR BEAT HERE', 672, 300, 34, 500, '#fff6fa', 'center', 9); }
}
function headA() { const L = [224, 375, 525, 675], R = [368, 518, 668, 819]; for (let i = 0; i < 4; i++) { const k = page() * 4 + i; if (k >= S.seg.length) break; const on = k === cur(), l = L[i] + 1, r = R[i] - 1, t = 181, b = 216; if (on) { for (let q = 5; q; q--) rl(l, t, r, b, 6, 2 + q * 2.4, 'rgba(240,50,120,.075)'); rf(l, t, r, b, 6, '#cd3470'); for (let q = 1; q < 8; q++) rf(l + q * 2.1, t + q * 1.7, r - q * 2.1, b - q * 1.7, 6, 'rgba(112,58,92,.17)'); } else if (hot && hot.k === 'chord' && hot.i === i) rf(l, t, r, b, 6, rgba(PK, .22)); rl(l, t, r, b, 6, on ? 2.4 : 1.7, on ? '#ff80b4' : '#c44276'); const n = chord(S.seg[k], 1); write(n, (l + r) / 2, 198.5, Math.min(23.5, 23.5 * 128 / width(n, 23.5, 500)), 500, on ? '#fff6fa' : '#ffb2d0', 'center', on ? 4 : 0); } }
function headB() { const n = S.seg.slice(page() * 4, page() * 4 + 4).map(s => chord(s)), lab = write('CHORD ANALYSIS:', 229, 198.5, 24, 400, '#bcc4cc') + 9, tot = n.reduce((a, t) => a + width(t, 24, 500), 0) + (n.length - 1) * 39, k = Math.min(1, (599 - lab) / tot); let x = 229 + lab; n.forEach((t, i) => { if (i) { g.strokeStyle = '#bcc4cc'; g.lineWidth = 1.7; g.beginPath(); g.moveTo(x + 9 * k, 198); g.lineTo(x + 29 * k, 198); g.moveTo(x + 23 * k, 192); g.lineTo(x + 29 * k, 198); g.lineTo(x + 23 * k, 204); g.stroke(); x += 39 * k; } const on = page() * 4 + i === cur(); x += write(t, x, 198.5, 24 * k, 500, on ? '#ffaace' : '#ff85b7', 'left', on ? 8 : 5); }); }
const LINE = a => `rgba(150,170,185,${a})`, FRAME = 'rgba(160,180,195,.55)';
function graph() {
  const L = 222, R = 1122, Tt = 228, B = 376, M = 302; box(L, Tt, R, B, 'rgba(120,150,175,.05)');
  for (const d of [10, 100, 1000, 10000]) for (let k = 1; k < 10; k++) { const f = d * k; if (f < 30 || f > 10000) continue; const x = L + (R - L) * Math.log10(f / 20) / 3; box(x - .5, Tt, x + .5, B, LINE(k === 1 ? .46 : .3)); }
  [[252, -6], [277, -12], [327, -24], [352, -36]].forEach(([y, d]) => { box(270, y - .5, 1094, y + .5, LINE(.3)); write(d + ' dB', 267, y, 14, 400, '#8a949e', 'right'); write('' + d, 1116, y, 14, 400, '#8a949e', 'right'); });
  g.save(); g.beginPath(); g.rect(L + 1, Tt + 1, R - L - 2, B - Tt - 2); g.clip();
  if (loud <= 0 && outline) { g.beginPath(); outline.forEach((v, i) => g.lineTo(L + (i + .5) * 2, M - 1 - 50 * v)); for (let i = 449; i >= 0; i--) g.lineTo(L + (i + .5) * 2, M + 1 + 50 * outline[i]); g.fillStyle = rgba(PK, .42); g.fill(); }
  const bend = v => Math.sign(v) * 68 * Math.pow(Math.min(1, Math.abs(v)), .75), wave = (c, k, s) => { g.beginPath(); for (let i = 0; i < COLS; i++) g.lineTo(L + i + .5, M - Math.max(.4, s * bend(c[((head + i) % COLS) * 2 + 1]))); for (let i = COLS - 1; i >= 0; i--) g.lineTo(L + i + .5, M + Math.max(.4, -s * bend(c[((head + i) % COLS) * 2]))); g.fillStyle = k; g.fill(); };
  wave(colO, 'rgba(236,62,128,.9)', 1); wave(colI, 'rgba(255,200,222,.85)', .6); box(L, M - .7, R, M + .7, '#ff96be');
  if (loud > 0) { const AT = [[6, 229], [0, 234], [-6, 252], [-12, 277], [-24, 327], [-36, 352], [-60, 374], [-90, 384]], Y = d => { if (d >= 6) return 229; for (let i = 1; i < 8; i++) if (d >= AT[i][0]) return AT[i][1] + (d - AT[i][0]) / (AT[i - 1][0] - AT[i][0]) * (AT[i - 1][1] - AT[i][1]); return 384; };
    [[spec[0], '#ffd8e8', 0], [spec[1], '#ff5496', 1]].forEach(([s, c, u]) => { g.beginPath(); g.moveTo(L, Y(s[0])); for (let i = 1; i < PTS - 1; i++) { const x = L + i * 4, y = Y(s[i]); g.quadraticCurveTo(x, y, x + 2, (y + Y(s[i + 1])) / 2); } g.lineTo(R, Y(s[PTS - 1])); g.lineJoin = 'round'; if (u) { g.strokeStyle = 'rgba(255,84,150,.22)'; g.lineWidth = 5; g.stroke(); } g.strokeStyle = c; g.lineWidth = 1.7; g.stroke(); }); }
  g.restore(); g.strokeStyle = FRAME; g.lineWidth = 1.4; g.strokeRect(L + .7, Tt + .7, R - L - 1.4, B - Tt - 1.4);
}
function roll() {
  const Tt = 228, H1 = 260, B = 376, X = [222, 447, 672, 897, 1122]; box(222, Tt, 1122, H1, 'rgba(120,150,175,.14)'); for (let y = 268.5; y < B - 3; y += 9) box(222, y, 1122, y + .8, LINE(.13)); for (let i = 0; i < 4; i++) for (let q = 1; q < 4; q++) box(X[i] + q * 56.25 - .4, H1, X[i] + q * 56.25 + .4, B, LINE(.2));
  const pg = S.seg.slice(page() * 4, page() * 4 + 4), N2 = pg.map(staff), all = N2.flat().map(n => n.st), lo = Math.min(...all), hi = Math.max(...all), c3 = 21; let q = 9, o = 327; if (hi > lo && (o - (hi - c3) * q < 270 || o + (c3 - lo) * q > 367)) { q = Math.min(9, 94 / (hi - lo)); o = 366 - (c3 - lo) * q; }
  pg.forEach((s, i) => { const on = page() * 4 + i === cur(); if (on || hot && hot.k === 'chord' && hot.i === i) box(X[i], Tt, X[i + 1], H1, rgba(PK, on ? .22 : .12)); write(chord(s), (X[i] + X[i + 1]) / 2, 244.5, 21, 400, on ? '#ffd6e6' : '#dee2e8', 'center');
    N2[i].forEach((m, n) => { const y = o - (m.st - c3) * q, h = Math.min(3.6, q * .4), w = write(m.name, X[i] + 5.5, y, Math.min(14, q * 1.56), 400, '#ccd2da'), l = X[i] + 11.5 + w, r = X[i + 1] - 3.5, st = n === 0 || n === 2; if (st) for (let k = 3; k; k--) rf(l - k * 1.3, y - h - k * 1.3, r + k * 1.3, y + h + k * 1.3, h + k, `rgba(240,50,120,${on ? .17 : .09})`); rf(l, y - h, r, y + h, h * .8, st ? on ? '#ff80b2' : '#ee5c94' : on ? '#c45280' : '#9e466e'); }); });
  for (let i = 1; i < 4; i++) box(X[i] - .7, Tt, X[i] + .7, B, FRAME); box(222, H1 - .7, 1122, H1 + .7, FRAME); g.strokeStyle = FRAME; g.lineWidth = 1.4; g.strokeRect(222.7, Tt + .7, 898.6, B - Tt - 1.4);
  const at = X[cur() % 4] + 1.5 + (T.on ? T.ph : 0) * 222; box(at - 4, H1, at + 4, B, rgba(PK, .16)); box(at - 2.2, H1, at + 2.2, B, rgba(PK, .3)); box(at - .9, H1, at + .9, B, '#ffb0ce');
}
function keys() {
  const L = 406, Tt = 387.5, B = 423, w = 714 / 46, bw = w * .6, bh = 23, SM = [0, 2, 4, 5, 7, 9, 11], bits = [T.lo, T.mid, T.hi, 0], lit = m => (bits[m >> 5] >>> (m & 31)) & 1;
  for (let pass = 0; pass < 2; pass++) for (let i = 0; i < 46; i++) { const s = i % 7, m = 24 + Math.floor(i / 7) * 12 + SM[s], l = L + i * w + .7, r = l + w - 1.4, sl = s && s !== 3, sr = s !== 2 && s !== 6 && i < 45, il = sl ? L + i * w + bw / 2 + .7 : l, ir = sr ? L + (i + 1) * w - bw / 2 - .7 : r, on = lit(m);
    if (!pass) { if (on) for (let k = 4; k; k--) rf(l - k * 1.6, Tt - k * 1.6, r + k * 1.6, B + k * 1.6, 2 + k, 'rgba(255,50,125,.09)'); continue; }
    g.beginPath(); [[il, Tt], [ir, Tt], [ir, Tt + bh], [r, Tt + bh], [r, B - 1], [r - 1, B], [l + 1, B], [l, B - 1], [l, Tt + bh], [il, Tt + bh]].forEach(p => g.lineTo(p[0], p[1])); g.fillStyle = on ? '#ff96c2' : '#644858'; g.fill(); if (on) box(il + 1.4, Tt + 1.4, ir - 1.4, B - 6, 'rgba(255,246,250,.42)');
    if (sr && lit(m + 1)) { const x = L + (i + 1) * w; for (let k = 3; k; k--) rf(x - bw / 2 - k * 1.4, Tt - k * 1.4, x + bw / 2 + k * 1.4, Tt + bh + k * 1.4, 2 + k, 'rgba(255,50,125,.1)'); rf(x - bw / 2 + .4, Tt, x + bw / 2 - .4, Tt + bh - 1.2, 1, '#f45c9c'); } }
}

/* ---------- Ratón y toque */
const at = e => { const r = cv.getBoundingClientRect(); return [(e.clientX - r.left) * W / r.width, (e.clientY - r.top) * H / r.height]; };
function zone(x, y) {
  const B = P[VIEW], inn = (l, t, r, b) => x >= l && x <= r && y >= t && y <= b, near = (a, b, r) => Math.hypot(x - a, y - b) <= r;
  for (const d of DIAL) if (near(d[1], d[2], d[3] + (d[3] > 40 ? 6 : 4))) return { k: 'knob', i: d[0] };
  if (near(mx(), MY, 46)) return { k: 'mode', i: -1 };
  const M = B ? [[856, 556, 897, 580], [898, 538, 946, 561], [941, 556, 990, 580]] : [[794, 556, 846, 580], [847, 538, 899, 562], [902, 556, 960, 580]]; for (let i = 0; i < 3; i++) if (inn(...M[i])) return { k: 'mode', i };
  if (B) { if (near(817.8, 611, 21)) return { k: 'voices', i: 0 }; const V = [[778, 586, 795, 603], [796, 566, 815, 588], [820, 566, 839, 588], [840, 586, 858, 603]]; for (let i = 0; i < 4; i++) if (inn(...V[i])) return { k: 'voices', i: i + 1 }; if (inn(790, 637, 846, 692)) return { k: 'tog', i: CHORUS }; if (inn(774, 696, 868, 712.5)) return { k: 'tog', i: OCTAVE }; if (inn(774, 713, 868, 731)) return { k: 'tog', i: HARMONY }; }
  if (inn(926, 34, 1058, 82)) return { k: 'ab' }; if (inn(514, 26, 832, 92)) return { k: 'title' }; if (inn(562, 454, 782, 494)) return { k: 'analyze' };
  for (let i = 0; i < 4 && page() * 4 + i < S.seg.length; i++) if (B ? inn(222 + i * 225, 228, 447 + i * 225, 376) : inn(224 + i * 150.3, 178, 368 + i * 150.3, 219)) return { k: 'chord', i };
  return null;
}
const help = z => !z ? '' : z.k === 'knob' || z.k === 'tog' ? SPEC[z.i].t + ' ' + text(z.i) : z.k === 'mode' ? 'MODE ' + (z.i < 0 ? text(MODE) : SPEC[MODE].n[z.i]) : z.k === 'voices' ? 'VOICES ' + P[VOICES] : z.k === 'ab' ? 'GO TO VIEW ' + (P[VIEW] ? 'A' : 'B') : z.k === 'title' ? 'SOUNDS & OPTIONS' : z.k === 'analyze' ? 'LOAD OR ANALYZE' : playing ? 'SET CHORD TO NOW' : 'HOLD THIS CHORD';
const set = (i, v) => { P[i] = v; push(); dirty = true; if (i === BYPASS) bypassButton(); };
const close = () => { const p = document.querySelector('.pop'); if (p) p.remove(); };
function menu(x, y, build) { close(); const d = document.createElement('div'); d.className = 'pop'; const st = $('stage'), add = (t, f, on, to = d) => { const b = document.createElement('button'); b.textContent = t; if (on) b.className = 'on'; b.onclick = () => { close(); f(); dirty = true; }; to.append(b); }, head = t => { const b = document.createElement('b'); b.textContent = t; d.append(b); }; build(add, head, d); st.append(d); const k = cv.clientWidth / W; d.style.left = clamp(x * k + 8, 4, st.clientWidth - d.offsetWidth - 4) + 'px'; d.style.top = clamp(y * k, 4, Math.max(4, st.clientHeight - d.offsetHeight - 4)) + 'px'; }
addEventListener('pointerdown', e => { if (!e.target.closest('.pop')) close(); }, true); addEventListener('keydown', e => { if (e.key === 'Escape') close(); });
const titleMenu = () => menu(540, 92, (add, head) => { head('Sonidos'); SOUNDS.forEach(s => add(s[0], () => { [MIX, FORMANT, GLUE, MODE, VOICES, CHORUS, OCTAVE, HARMONY].forEach((i, k) => P[i] = s[k + 1]); push(); say(s[0].toUpperCase()); })); head('Opciones'); add('Seguir la melodía de la voz', () => set(FOLLOW, P[FOLLOW] ? 0 : 1), P[FOLLOW]); add('Bypass (voz original)', () => set(BYPASS, P[BYPASS] ? 0 : 1), P[BYPASS]); });
const analyzeMenu = () => menu(560, 300, add => { add('Cargar mi beat o canción…', () => $('fb').click()); add('Analizar otra vez el beat puesto', () => guarded(async () => { await ready(); await analyse(); })); add('Usar acordes de fábrica', () => { const b = S.bpm; S = factory(); S.bpm = b; held = 0; pushS(); replan(); }, !S.src); });
const chordMenu = k => menu(236 + k % 4 * (P[VIEW] ? 225 : 150), P[VIEW] ? 262 : 219, (add, head, d) => { const s = S.seg[k], ch = f => () => { f(); S.src = 1; S.conf = 1; held = clamp(held, 0, S.seg.length - 1); pushS(); }; head('Nota'); const a = document.createElement('div'); a.className = 'grid'; d.append(a); for (let r = 0; r < 12; r++) add(pitch(r), ch(() => s[0] = r), s[0] === r, a); head('Tipo'); ['mayor', 'menor (m)', '7', 'maj7', 'm7'].forEach((t, q) => add(t, ch(() => s[1] = q), s[1] === q)); head('Duración'); const b = document.createElement('div'); b.className = 'grid'; d.append(b); [1, 2, 3, 4, 8].forEach(n => add('' + n, ch(() => s[2] = n), s[2] === n, b)); if (S.seg.length < 32) add('Duplicar', ch(() => S.seg.splice(k, 0, s.slice()))); if (S.seg.length > 1) add('Quitar', ch(() => S.seg.splice(k, 1))); });
function pick(k) {
  if (!playing) { held = k; send({ hold: k }); return say('HOLDING ' + chord(S.seg[k])); }
  const beat0 = ((ctx.currentTime - t0) % len) * S.bpm / 60; let bar = Math.floor(beat0 / 4) * 4; if (beat0 - bar > 3.5) bar += 4; S.anchor = bar - S.seg.slice(0, k).reduce((a, s) => a + s[2], 0); pushS(); say('CHORDS ALIGNED');
}
let last = 0, lastZ = '', press = 0;
cv.addEventListener('pointerdown', e => {
  const [x, y] = at(e), z = zone(x, y); if (!z || e.button) return; const now = performance.now(), key = z.k + z.i, dbl = now - last < 350 && key === lastZ; last = now; lastZ = key;
  if (z.k === 'knob') { if (dbl || e.ctrlKey) { set(z.i, SPEC[z.i].d); say(help(z)); return; } drag = { z, y: e.clientY, x: e.clientX, v: norm(z.i), m: 0 }; cv.setPointerCapture(e.pointerId); e.preventDefault(); cv.focus({ preventScroll: true }); }
  else if (z.k === 'mode' || z.k === 'voices') { const i = z.k === 'mode' ? MODE : VOICES; if (z.k === 'mode' ? z.i >= 0 : z.i > 0) set(i, z.i); else { drag = { z, y: e.clientY, x: e.clientX, v: norm(i), m: 0 }; cv.setPointerCapture(e.pointerId); } }
  else if (z.k === 'tog') set(z.i, P[z.i] ? 0 : 1); else if (z.k === 'ab') set(VIEW, P[VIEW] ? 0 : 1); else if (z.k === 'title') titleMenu(); else if (z.k === 'analyze') analyzeMenu();
  else if (z.k === 'chord') { const k = page() * 4 + z.i; if (e.pointerType === 'mouse') pick(k); else { press = setTimeout(() => { press = 0; chordMenu(k); }, 480); cv.addEventListener('pointerup', () => { if (press) { clearTimeout(press); press = 0; pick(k); } }, { once: true }); } return; }
  say(help(z));
});
cv.addEventListener('pointermove', e => {
  if (drag) { const k = W / cv.clientWidth, d = ((e.clientX - drag.x) - (e.clientY - drag.y)) * k; drag.x = e.clientX; drag.y = e.clientY; drag.m += Math.abs(d); const i = drag.z.k === 'knob' ? drag.z.i : drag.z.k === 'mode' ? MODE : VOICES, s = SPEC[i];
    if (s.n) { drag.v = clamp(drag.v + d / 130, 0, 1); if (drag.m > 6) { const v = Math.round(s.a + drag.v * (s.b - s.a)); if (v !== P[i]) set(i, v); } } else { drag.v = clamp(drag.v + d / (e.shiftKey ? 2200 : 220), 0, 1); let v = drag.v; if (s.a < 0 && Math.abs(v - .5) < .006) v = .5; set(i, s.a + v * (s.b - s.a)); } say(help(drag.z)); return; }
  const z = zone(...at(e)); if ((z && z.k + z.i) !== (hot && hot.k + hot.i)) { hot = z; dirty = true; cv.style.cursor = !z ? 'default' : z.k === 'knob' ? 'ns-resize' : 'pointer'; if (z && e.pointerType === 'mouse') say(help(z), 70); }
});
const up = () => { if (drag && drag.m < 6) { if (drag.z.k === 'mode') { set(MODE, (P[MODE] + 1) % 3); say(help(drag.z)); } if (drag.z.k === 'voices') { set(VOICES, P[VOICES] % 4 + 1); say(help(drag.z)); } } drag = null; };
cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', () => { drag = null; }); cv.addEventListener('pointerleave', () => { if (!drag && hot) { hot = null; dirty = true; } });
cv.addEventListener('contextmenu', e => { e.preventDefault(); const z = zone(...at(e)); if (z && z.k === 'chord') chordMenu(page() * 4 + z.i); });
cv.addEventListener('wheel', e => { const z = zone(...at(e)); if (!z || !['knob', 'mode', 'voices'].includes(z.k)) return; e.preventDefault(); const i = z.k === 'knob' ? z.i : z.k === 'mode' ? MODE : VOICES, s = SPEC[i]; set(i, clamp(P[i] - Math.sign(e.deltaY) * (s.n ? 1 : (s.b - s.a) * (e.shiftKey ? .004 : .02)), s.a, s.b)); say(help(z)); }, { passive: false });
cv.addEventListener('touchstart', e => { const t = e.touches[0], z = zone(...at(t)); if (z && ['knob', 'mode', 'voices'].includes(z.k)) e.preventDefault(); }, { passive: false });
cv.addEventListener('keydown', e => { if (e.key === ' ') { e.preventDefault(); $('play').click(); } });

/* ---------- Reloj */
let tick = 0;
function loop(now) {
  requestAnimationFrame(loop); if (now - tick < 30) return; tick = now;
  for (let k = 0; k < 2; k++) { const v = peak[k]; peak[k] = 0; const was = seg16(lvl[k]) * 32 + seg16(hold[k]); lvl[k] = Math.max(v, lvl[k] * .905); if (v >= hold[k]) { hold[k] = v; holdT[k] = 30; } else if (holdT[k] > 0) holdT[k]--; else hold[k] *= .88; if (seg16(lvl[k]) * 32 + seg16(hold[k]) !== was) dirty = true; }
  if (fresh) { fresh = false; let m = 0; for (let i = 0; i < COLS * 2; i++) m = Math.max(m, Math.abs(colO[i]), Math.abs(colI[i])); loud = m > .002 ? 20 : loud - 1; if (loud > 0 || T.on) { if (!P[VIEW]) { spectrum(0); spectrum(1); } dirty = true; } }
  if (msgT > 0 && --msgT === 0) { msg = ''; dirty = true; }
  if (dirty) { dirty = false; draw(); }
}
new ResizeObserver(() => { dirty = true; }).observe(cv); if (document.fonts) document.fonts.ready.then(() => { dirty = true; });
const boot = d => { if (d && Array.isArray(d.P) && d.P.length === P.length) { P = d.P.map(Number); bypassButton(); dirty = true; } }, hotr = window.claude && window.claude.hot;
if (hotr && hotr.snapshot) hotr.snapshot(() => ({ P })); if (hotr && hotr.ready) hotr.ready(boot); else if (hotr) boot(hotr.data);
requestAnimationFrame(loop);
}
