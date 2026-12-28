/*  Pruebas del plugin completo sin DAW y capturas de la interfaz:
        vox_panel <carpeta>      escribe modo-a.png, modo-b.png... y sale con error si algo falla                          */
#include "../src/gui/Panel.h"
#include "Signals.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/vstguiinit.h"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <thread>
#if defined(_WIN32)
 #include <windows.h>
 #include <objbase.h>
#elif defined(__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
#else
 #include <dlfcn.h>
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO_WARNINGS
#include "../external/stb_image_write.h"

void* moduleHandle = nullptr;                   // en el plugin lo define el punto de entrada del SDK

using namespace vox;
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace
{
int failures = 0;
void check (bool ok, const std::string& what, const std::string& detail = {}) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << (detail.empty() ? "" : "  [" + detail + "]") << std::endl; failures += ok ? 0 : 1; }

void savePng (VSTGUI::CBitmap& b, const std::string& path)
{
    auto p = b.getPlatformBitmap();  auto a = p->lockPixels (true);
    const int w = (int) p->getSize().x, h = (int) p->getSize().y;
    std::vector<unsigned char> rgb ((size_t) (w * h * 3));
    int R = 0, G = 1, B = 2;
    switch (a->getPixelFormat()) { case VSTGUI::IPlatformBitmapPixelAccess::kARGB: R = 1; G = 2; B = 3; break; case VSTGUI::IPlatformBitmapPixelAccess::kRGBA: break; case VSTGUI::IPlatformBitmapPixelAccess::kABGR: B = 1; G = 2; R = 3; break; case VSTGUI::IPlatformBitmapPixelAccess::kBGRA: B = 0; R = 2; break; }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const auto* s = a->getAddress() + (size_t) y * a->getBytesPerRow() + (size_t) x * 4; auto* d = &rgb[(size_t) ((y * w + x) * 3)]; d[0] = s[R]; d[1] = s[G]; d[2] = s[B]; }
    const bool jpg = path.size() > 4 && path.substr (path.size() - 4) == ".jpg";
    if (FILE* f = std::fopen (path.c_str(), "wb")) { if (jpg) stbi_write_jpg_to_func ([] (void* c, void* d, int n) { std::fwrite (d, 1, (size_t) n, (FILE*) c); }, f, w, h, 3, rgb.data(), 88); else stbi_write_png_to_func ([] (void* c, void* d, int n) { std::fwrite (d, 1, (size_t) n, (FILE*) c); }, f, w, h, 3, rgb.data(), w * 3); std::fclose (f); }
}
double drawMs = 0;
void shot (Panel& p, double width, double scale, const std::string& path)
{
    const VSTGUI::CPoint size (std::round (width), std::round (width * Panel::H / Panel::W));
    p.setViewSize (VSTGUI::CRect (VSTGUI::CPoint(), size), true);
    auto c = VSTGUI::COffscreenContext::create (size, scale);
    if (! c) { check (false, "captura " + path); return; }
    c->beginDraw();  p.draw (c);  c->endDraw();
    c->beginDraw();  const auto t0 = std::chrono::steady_clock::now();  for (int i = 0; i < 10; ++i) p.draw (c);  drawMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / 10;  c->endDraw();
    savePng (*c->getBitmap(), path);
}
struct Runner
{
    Plugin& plugin;  double sr = 48000, bpm = 128;  int64 pos = 0;  bool playing = true;
    std::vector<float> l = std::vector<float> (512), r = l, ol = l, orr = l, s = l;
    void run (const std::vector<float>& voice, const std::vector<float>* side, int blocks, ParameterChanges* changes = nullptr)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (size_t i = 0; i < 512; ++i) { l[i] = r[i] = voice.empty() ? 0.0f : voice[((size_t) pos + i) % voice.size()]; if (side) s[i] = (*side)[((size_t) pos + i) % side->size()]; }
            float* in[] { l.data(), r.data() };  float* sc[] { s.data(), s.data() };  float* out[] { ol.data(), orr.data() };
            AudioBusBuffers ib[2] {}, ob {};
            ib[0].numChannels = 2; ib[0].channelBuffers32 = in;  ib[1].numChannels = side ? 2 : 0; ib[1].channelBuffers32 = side ? sc : nullptr;  ob.numChannels = 2; ob.channelBuffers32 = out;
            ProcessContext c {};  c.state = ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid | (playing ? ProcessContext::kPlaying : 0);  c.tempo = bpm;  c.sampleRate = sr;  c.projectTimeMusic = (double) pos / sr * bpm / 60;
            ProcessData d {};  d.processMode = kRealtime;  d.symbolicSampleSize = kSample32;  d.numSamples = 512;  d.numInputs = 2;  d.numOutputs = 1;  d.inputs = ib;  d.outputs = &ob;  d.processContext = &c;  d.inputParameterChanges = changes;
            plugin.process (d);  if (playing) pos += 512;
            changes = nullptr;
        }
    }
};
}

int main (int argc, char** argv)
{
   #if defined(_WIN32)
    CoInitialize (nullptr);
    VSTGUI::init (GetModuleHandle (nullptr));
   #elif defined(__APPLE__)
    VSTGUI::init (CFBundleGetMainBundle());
   #else
    VSTGUI::init (dlopen (nullptr, RTLD_LAZY));
   #endif
    const std::string dir = argc > 1 ? argv[1] : ".";
    {
    auto host = owned (new HostApplication);
    auto plugin = owned (new Plugin);
    check (plugin->initialize (static_cast<IHostApplication*> (host.get())) == kResultOk, "initialize");
    ProcessSetup setup { kRealtime, kSample32, 512, 48000 };
    check (plugin->setupProcessing (setup) == kResultOk && plugin->setActive (true) == kResultOk, "Se activa a 48 kHz");

    // ----- capturas con audio de verdad
    const auto voice = signals::voice (48000, 7.5, { 60, 60, 63, 62, 63, 63, 68, 67, 65, 65, 68, 67, 67, 65, 62, 59 }, true, 0.42f);
    plugin->engine().scopeOn = true;
    auto panel = VSTGUI::makeOwned<Panel> (*plugin, Panel::Host {});
    Runner run { *plugin };
    shot (*panel, 1344, 1, dir + "/inicio.png");
    auto play = [&] (int blocks) { for (int i = 0; i < blocks; i += 3) { run.run (voice, nullptr, 3); panel->tick(); } };
    auto p = defaultProgression();  p.source = 1;  p.confidence = 1;  plugin->adopt (p);
    run.pos = 48000 * 15 + 9000;  play (330);
    shot (*panel, 1344, 1, dir + "/modo-a.png");
    std::cout << "        dibujar el panel entero: " << drawMs << " ms" << std::endl;
    shot (*panel, 1142, 1, dir + "/modo-a-85.png");  shot (*panel, 1142, 1, dir + "/a.jpg");
    play (150);  plugin->edit (kView, 1);  plugin->edit (kOctave, 1);  plugin->edit (kVoices, 1.0 / 3);  play (3);
    check (panel->viewB(), "El interruptor A/B cambia la vista");
    shot (*panel, 1344, 1, dir + "/modo-b.png");
    shot (*panel, 806, 2, dir + "/modo-b-retina.png");  shot (*panel, 1142, 1, dir + "/b.jpg");
    // progresión larga y con notas agudas
    Progression q;  q.count = 7;  q.keyRoot = 4;  q.keyMinor = false;  q.bpm = 92.5f;  q.source = 1;  q.confidence = 1;
    const vox::Chord cs[] { { 4, Quality::maj7 }, { 1, Quality::min7 }, { 9, Quality::maj7 }, { 11, Quality::dom7 }, { 3, Quality::minor }, { 8, Quality::major }, { 6, Quality::min7 } };
    for (int i = 0; i < 7; ++i) q.seg[(size_t) i] = { cs[i], 2 };
    plugin->adopt (q);  panel->tick();  shot (*panel, 1344, 1, dir + "/modo-b-largo.png");
    plugin->edit (kView, 0);  plugin->edit (kMode, 0.5);  plugin->edit (kMix, 0.3);  plugin->edit (kFormant, 0.8);  panel->tick();  shot (*panel, 1344, 1, dir + "/modo-a-largo.png");

    // ----- ratón
    {
        panel->setViewSize (VSTGUI::CRect (0, 0, 672, 378), true);               // a la mitad: las zonas tienen que escalar
        plugin->adopt (defaultProgression(), {});  plugin->edit (kMix, 0.5);  panel->tick();
        const VSTGUI::MouseEventButtonState left (VSTGUI::MouseButton::Left);
        auto at = [] (double x, double y) { return VSTGUI::CPoint (x / 2, y / 2); };
        auto press = [&] (double x, double y, int clicks = 1) { VSTGUI::MouseDownEvent e (at (x, y), left);  e.clickCount = (uint32_t) clicks;  panel->onMouseDownEvent (e); };
        auto move = [&] (double x, double y, bool shift = false) { VSTGUI::MouseMoveEvent e (at (x, y), left);  if (shift) e.modifiers.add (VSTGUI::ModifierKey::Shift);  panel->onMouseMoveEvent (e); };
        auto lift = [&] (double x, double y) { VSTGUI::MouseUpEvent e;  e.mousePosition = at (x, y);  e.buttonState = left;  panel->onMouseUpEvent (e); };
        auto click = [&] (double x, double y) { press (x, y); lift (x, y); panel->tick(); };
        press (265, 620);  move (265, 576);  const double up = plugin->normal (kMix);  move (265, 532, true);  const double fine = plugin->normal (kMix);  lift (265, 532);
        check (std::abs (up - 0.7) < 0.001 && fine > up && fine < up + 0.03, "Arrastrar una perilla, y fino con Shift", paramText (kMix, up) + " -> " + paramText (kMix, fine));
        press (265, 620, 2);  lift (265, 620);  check (std::abs (plugin->normal (kMix) - 0.75) < 1e-9, "Doble clic: valor de fabrica");
        { VSTGUI::MouseWheelEvent w;  w.mousePosition = at (469, 620);  w.deltaY = 1;  const double was = plugin->normal (kFormant);  panel->onMouseWheelEvent (w);  check (plugin->normal (kFormant) > was, "Rueda del raton"); }
        plugin->edit (kMode, 1);  panel->tick();  click (817, 568);  const double talk = plugin->normal (kMode);  click (873, 630);  check (talk == 0 && plugin->normal (kMode) == 0.5, "MODE: clic en el nombre o en la perilla");
        const double chorus = plugin->normal (kChorus);  click (818, 680);  check (plugin->normal (kChorus) == chorus, "En A no se tocan controles que no se ven");
        click (990, 58);  check (panel->viewB(), "Palanca A/B");
        click (818, 680);  check (plugin->normal (kChorus) != chorus, "Boton CHORUS");
        const double oct = plugin->normal (kOctave), har = plugin->normal (kHarmony);  click (820, 704);  click (820, 721);  check (plugin->normal (kOctave) != oct && plugin->normal (kHarmony) != har, "+OCTAVE y +HARMONY");
        click (847, 594);  check (plugin->normal (kVoices) == 1, "VOICES 4");
        run.playing = false;  run.run (voice, nullptr, 2);  click (1000, 300);  run.run (voice, nullptr, 2);  check (plugin->engine().telemetry.segment == 3, "Con el host parado, un clic sostiene ese acorde");
        run.playing = true;  run.pos = (int64) (48000 * 60.0 / 128 * 21.0);  run.run (voice, nullptr, 2);  panel->tick();  click (560, 300);  run.run (voice, nullptr, 2);
        check (plugin->engine().telemetry.segment == 1 && std::abs (plugin->harmony().progression.anchor - 16.0) < 1e-9, "En marcha, un clic hace que ese acorde empiece en este compas", "inicio " + std::to_string (plugin->harmony().progression.anchor));
        click (990, 58);  plugin->adopt (q);  panel->tick();
    }

    // ----- acoplar parámetros automatizados
    { ParameterChanges ch (4);  int32 i = 0;  auto* qv = ch.addParameterData (kMix, i);  qv->addPoint (0, 0.0, i);  auto* q2 = ch.addParameterData (vox::kInput, i);  q2->addPoint (0, 0.5, i);  auto* q3 = ch.addParameterData (vox::kOutput, i);  q3->addPoint (0, 0.5, i);
      run.run (voice, nullptr, 1, &ch);  run.run (voice, nullptr, 12);  float d = 0;  for (size_t k = 0; k < 512; ++k) d = std::max (d, std::abs (run.ol[k] - run.l[k]));  check (d == 0, "La automatizacion del host llega al sonido (MIX 0 % = voz intacta)"); }

    // ----- estado
    plugin->edit (kGlue, 0.77);  plugin->edit (kMode, 0);  plugin->uiScale = 1.25f;
    MemoryStream saved;  const bool stored = plugin->getState (&saved) == kResultOk;  check (stored, "Guarda el estado", std::to_string (saved.getSize()) + " bytes");
    {
        auto other = owned (new Plugin);  other->initialize (static_cast<IHostApplication*> (host.get()));
        int64 at;  saved.seek (0, IBStream::kIBSeekSet, &at);
        check (other->setState (&saved) == kResultOk, "Carga el estado");
        bool same = true;  for (int i = 0; i < kParamCount; ++i) if (i != kMix) same = same && std::abs (other->normal (i) - plugin->normal (i)) < 1e-9;
        const auto h = other->harmony().progression;
        check (same && h.count == 7 && h.seg[3].chord == q.seg[3].chord && h.keyRoot == 4 && std::abs (h.bpm - 92.5f) < 1e-6f && other->uiScale == 1.25f, "Todo vuelve igual: controles, vista, acordes, KEY, BPM y tamano");
        MemoryStream again;  other->getState (&again);  check (again.getSize() == saved.getSize() && std::memcmp (again.getData(), saved.getData(), (size_t) saved.getSize()) == 0, "Guardar - cargar - guardar da los mismos bytes");

        std::mt19937 rng (5);  int accepted = 0;
        for (int k = 0; k < 4000; ++k)
        {
            std::vector<char> b (saved.getData(), saved.getData() + saved.getSize());
            if (k % 2) b.resize (rng() % b.size()); else for (int j = 0; j < 6; ++j) b[rng() % b.size()] = (char) rng();
            MemoryStream bad;  int32 n;  bad.write (b.data(), (int32) b.size(), &n);  bad.seek (0, IBStream::kIBSeekSet, &at);
            accepted += other->setState (&bad) == kResultOk;
            const auto g = other->harmony().progression;  if (g.count < 1 || g.count > kMaxSegments) { check (false, "estado danado"); break; }
        }
        check (true, "4000 estados danados no rompen nada", std::to_string (accepted) + " aprovechables");
        MemoryStream empty;  check (other->setState (&empty) != kResultOk, "Un estado vacio se rechaza");
        other->terminate();
    }

    // ----- textos de los parámetros
    { bool ok = true; std::string bad; for (int i = 0; i < kParamCount; ++i) for (double v : { 0.0, 0.25, 0.5, 0.813, 1.0 }) { String128 t; plugin->getParamStringByValue ((ParamID) i, v, t); double back = -1; plugin->getParamValueByString ((ParamID) i, t, back); const double want = spec (i).toNormal (spec (i).toPlain (v)); if (std::abs (back - want) > 0.011) { ok = false; bad += std::string (spec (i).title) + " " + paramText (i, v) + "; "; } } check (ok, "Texto y valor de cada parametro van y vuelven", bad); }

    // ----- hilos: audio, interfaz, análisis y estado a la vez
    {
        signals::BeatSpec b;  b.sr = 48000;  b.seconds = 30;  const auto d = defaultProgression();  for (int i = 0; i < 4; ++i) b.seg.push_back (d.seg[(size_t) i]);
        const auto beat = signals::beat (b);
        plugin->adopt (d, {});  std::atomic<bool> stop { false };  run.pos = 48000 * 3;
        std::thread audio ([&] { while (! stop) { run.run (voice, &beat, 1); std::this_thread::sleep_for (std::chrono::microseconds (900)); } });
        plugin->job().listen (true);
        int ticks = 0;  bool heard = false;
        for (; ticks < 1200 && ! heard; ++ticks) { panel->tick(); if (ticks % 5 == 0) plugin->edit (kMode, (ticks / 5 % 3) * 0.5); if (ticks % 11 == 0) { MemoryStream m; plugin->getState (&m); } heard = plugin->harmony().progression.source == 2 && plugin->harmony().progression.count == 4; std::this_thread::sleep_for (std::chrono::milliseconds (10)); }
        shot (*panel, 1344, 1, dir + "/escuchando.png");
        plugin->job().listen (false);  stop = true;  audio.join();
        const auto g = plugin->harmony().progression;
        std::string names;  for (int i = 0; i < g.count; ++i) names += chordName (g.seg[(size_t) i].chord, g.keyRoot, g.keyMinor) + " ";
        check (heard && g.count == 4 && g.keyRoot == 0 && g.keyMinor, "Escucha el sidechain mientras todo se mueve a la vez", names + keyName (g.keyRoot, g.keyMinor));
    }
    panel = nullptr;
    plugin->setActive (false);  plugin->terminate();
    }
    VSTGUI::exit();
    std::cout << (failures ? "\nFALLOS: " + std::to_string (failures) : std::string ("\nTODO CORRECTO")) << std::endl;
    return failures ? 1 : 0;
}
