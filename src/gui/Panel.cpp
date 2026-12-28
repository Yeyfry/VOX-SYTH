#include "Panel.h"
#include "../plugin/version.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cgradient.h"
#include "vstgui/lib/idatapackage.h"
#include <cmath>
#include <cstdio>

using namespace VSTGUI;

namespace vox
{
namespace
{
constexpr double kPi = 3.14159265358979;
const CColor pinkText (255, 133, 183), pinkLit (255, 122, 175), pinkLine (232, 66, 128), pale (255, 214, 230), grey (188, 196, 204), dim (138, 148, 158), white (255, 246, 250);
CColor alpha (CColor c, double a) { c.alpha = (uint8_t) std::clamp (a * 255.0, 0.0, 255.0); return c; }

struct Dial { int id; double x, y, r, p0, p1, w; };
constexpr Dial dials[] { { kMix, 265.6, 620.4, 62, 37, 60, 4.2 }, { kFormant, 469.6, 620.4, 62, 37, 60, 4.2 }, { kGlue, 673.7, 620.4, 62, 37, 60, 4.2 },
                         { kInput, 1151.6, 592.6, 23, 11, 21, 2.6 }, { kOutput, 1151.6, 680.4, 23, 11, 21, 2.6 } };
constexpr double modeAngle[] { -32, 0, 29.5 }, voiceAngle[] { -72, -26, 26, 72 };
double modeX (bool b) { return b ? 921.2 : 873.2; }
constexpr double modeY = 630, voicesX = 817.8, voicesY = 611;

void fill (CDrawContext& c, double l, double t, double r, double b, CColor k) { c.setFillColor (k); c.drawRect (CRect (l, t, r, b), kDrawFilled); }
void roundFill (CDrawContext& c, double l, double t, double r, double b, double rad, CColor k) { if (auto p = owned (c.createRoundRectGraphicsPath (CRect (l, t, r, b), rad))) { c.setFillColor (k); c.drawGraphicsPath (p, CDrawContext::kPathFilled); } }
void roundLine (CDrawContext& c, double l, double t, double r, double b, double rad, double w, CColor k) { if (auto p = owned (c.createRoundRectGraphicsPath (CRect (l, t, r, b), rad))) { c.setFrameColor (k); c.setLineWidth (w); c.drawGraphicsPath (p, CDrawContext::kPathStroked); } }
void disc (CDrawContext& c, double x, double y, double r, CColor k) { c.setFillColor (k); c.drawEllipse (CRect (x - r, y - r, x + r, y + r), kDrawFilled); }

std::string upper (std::string s) { for (auto& ch : s) ch = (char) std::toupper ((unsigned char) ch); return s; }
/** Altura en el pentagrama de una nota, según cómo se escribe: C3 = 21. */
int staffStep (int midi, int key, bool minor)
{
    const auto n = noteName (midi, key, minor, true);
    static constexpr int step[] { 5, 6, 0, 1, 2, 3, 4 };                       // A B C D E F G
    int octave = midi / 12 - 1;
    if (const auto d = n.find_first_of ("-0123456789"); d != std::string::npos) octave = std::atoi (n.c_str() + d);
    return octave * 7 + step[std::clamp (n[0] - 'A', 0, 6)];
}
class Drop : public DropTargetAdapter, public NonAtomicReferenceCounted
{
public:
    explicit Drop (Panel& p) : panel (p) {}
    DragOperation onDragEnter (DragEventData d) override { file = path (d); if (! file.empty()) panel.setDropGlow (true); return op(); }
    DragOperation onDragMove (DragEventData) override { return op(); }
    void onDragLeave (DragEventData) override { panel.setDropGlow (false); }
    bool onDrop (DragEventData d) override { panel.setDropGlow (false); file = path (d); if (file.empty()) return false; panel.acceptFile (file); return true; }
private:
    DragOperation op() const { return file.empty() ? DragOperation::None : DragOperation::Copy; }
    static std::string path (const DragEventData& d)
    {
        for (uint32_t i = 0; i < d.drag->getCount(); ++i)
        {
            const void* b = nullptr;  IDataPackage::Type t;
            if (const auto n = d.drag->getData (i, b, t); n > 0 && t == IDataPackage::kFilePath)
            {
                std::string s ((const char*) b, n);
                while (! s.empty() && s.back() == 0) s.pop_back();
                return s;
            }
        }
        return {};
    }
    Panel& panel;  std::string file;
};
} // namespace

Panel::Panel (Plugin& p, Host h) : CView (CRect (0, 0, W, H)), plugin (p), host (std::move (h)), skin (Skin::shared())
{
    setWantsFocus (false);
    for (int i = 0; i < kParamCount; ++i) shown[(size_t) i] = plugin.normal (i);
    harmony = plugin.harmony();
}
void Panel::setViewSize (const CRect& r, bool inv) { CView::setViewSize (r, inv); setMouseableArea (r); }
CPoint Panel::toPanel (CPoint p) const { const auto& v = getViewSize(); return { (p.x - v.left) * W / v.getWidth(), (p.y - v.top) * H / v.getHeight() }; }
CRect Panel::fromPanel (double l, double t, double r, double b) const
{
    const auto& v = getViewSize();  const double x = v.getWidth() / W, y = v.getHeight() / H;
    CRect c (std::floor (v.left + l * x), std::floor (v.top + t * y), std::ceil (v.left + r * x), std::ceil (v.top + b * y));
    return c;
}
int Panel::page() const { return segment / 4; }

//============================================================================== Reloj
void Panel::tick()
{
    auto& e = plugin.engine();
    const auto& t = e.telemetry;
    bool screen = scope.update (e, plugin.sampleRate());

    if (const auto h = plugin.harmony(); h.version != harmony.version) { const bool analysed = h.progression.source != 0; harmony = h; screen = true; if (analysed) plugin.markDirty(); }
    const int seg = std::clamp (t.playing.load() ? t.segment.load() : e.manual.load(), 0, std::max (0, harmony.progression.count - 1));
    const float ph = t.playing.load() ? t.phase.load() : 0.0f;
    if (seg != segment || std::abs (ph - phase) > 0.002f) { screen = true; segment = seg; phase = ph; }
    if (const uint64_t a = t.notesLow, b = t.notesHigh; a != lo || b != hi) { lo = a; hi = b; screen = true; }
    if (const bool m = t.midi; m != midi) { midi = m; screen = true; }

    const auto s = plugin.job().state();
    const int pc = s == AnalysisJob::State::listening ? (int) plugin.job().heardSeconds() : (int) (plugin.job().progress() * 100);
    if (s != state || pc != percent) { if (s == AnalysisJob::State::failed && s != state) failTicks = 120; state = s; percent = pc; screen = true; }
    if (failTicks > 0 && --failTicks == 0) screen = true;
    if (messageTicks > 0 && --messageTicks == 0) { message.clear(); screen = true; }

    bool controls = false;
    for (int i = 0; i < kParamCount; ++i)
        if (const double v = plugin.normal (i); v != shown[(size_t) i])
        {
            const bool view = i == kView;  shown[(size_t) i] = v;
            if (view) { invalid(); return; }
            controls = true;
        }
    if (controls) { touch (140, 530, 992, 745); touch (1120, 560, 1184, 712); }

    // Medidores: -45 a 0 dBFS en 16 segmentos; caída de 26 dB/s y pico retenido un segundo
    for (size_t k = 0; k < 2; ++k)
    {
        const float now = k == 0 ? std::max (t.in[0].load(), t.in[1].load()) : std::max (t.out[0].load(), t.out[1].load());
        level[k] = std::max (now, level[k] * 0.905f);
        if (now >= hold[k]) { hold[k] = now; holdTicks[k] = 30; } else if (holdTicks[k] > 0) --holdTicks[k]; else hold[k] *= 0.88f;
        auto seg16 = [] (float g) { return std::clamp ((int) std::ceil ((gainToDb (g) + 45.0f) / 45.0f * 16.0f), 0, 16); };
        if (const int n = seg16 (level[k]) * 32 + seg16 (hold[k]); n != lit[k]) { lit[k] = n; touch (k == 0 ? 1032 : 1076, 546, k == 0 ? 1056 : 1100, 708); }
    }
    if (screen) touchScreen();
}

//============================================================================== Dibujo
void Panel::ensureSkin (double pixels)
{
    const auto& v = getViewSize();
    if (background[0] && pixels == pixelScale && builtFor == v.getSize()) return;
    pixelScale = pixels;  builtFor = v.getSize();
    const double kx = v.getWidth() / W * pixels, ky = v.getHeight() / H * pixels;
    for (int m = 0; m < 2; ++m)
    {
        background[m] = skin->render (m == 0 ? Skin::bgA : Skin::bgB, 0, 0, 1, 1, (int) std::lround (v.getWidth() * pixels), (int) std::lround (v.getHeight() * pixels), pixels);
        // El selector se recorta en píxeles enteros para que caiga exactamente sobre el fondo
        const int l = (int) std::floor ((modeX (m == 1) - 52) * kx), t = (int) std::floor ((modeY - 52) * ky), n = (int) std::ceil (104 * kx), h = (int) std::ceil (104 * ky);
        const double fx = l / kx - (modeX (m == 1) - 52), fy = t / ky - (modeY - 52);
        for (int i = 0; i < 3; ++i)
        {
            const double x = std::max (0.0, fx + 1.0), y = std::max (0.0, fy + 1.0), w = std::min (102.0, n / kx - 1), hh = std::min (102.0, h / ky - 1);
            selector[m][i] = skin->render (m == 0 ? Skin::modeA : Skin::modeB, (i * 104 + x) / 312, y / 104, w / 312, hh / 104, (int) std::lround (w * kx), (int) std::lround (hh * ky), pixels);
        }
    }
}
void Panel::draw (CDrawContext* c) { drawRect (c, getViewSize()); }
void Panel::drawRect (CDrawContext* ctx, const CRect& update)
{
    const double pixels = std::max (1.0, ctx->getScaleFactor());
    ensureSkin (pixels);
    const auto& v = getViewSize();
    const int b = viewB() ? 1 : 0;
    ctx->setDrawMode (kAntiAliasing | kNonIntegralMode);
    ctx->setLineStyle (CLineStyle (CLineStyle::kLineCapRound, CLineStyle::kLineJoinRound));
    if (background[b]) ctx->drawBitmap (background[b], v);
    CGraphicsTransform tr;  tr.scale (v.getWidth() / W, v.getHeight() / H).translate (v.left, v.top);
    CDrawContext::Transform scaled (*ctx, tr);
    if (update.bottom > fromPanel (0, 440, 1, 1).top) drawControls (*ctx);
    if (update.top < fromPanel (0, 0, 1, 436).bottom && update.bottom > fromPanel (0, 166, 1, 167).top) drawScreen (*ctx);
    if (hot.kind == Kind::title) roundFill (*ctx, 514, 26, 832, 92, 8, alpha (white, 0.07));
    if (hot.kind == Kind::ab) roundFill (*ctx, 926, 34, 1058, 82, 8, alpha (white, 0.08));
    if (shown[kBypass] > 0.5) letters.draw (*ctx, "BYPASS", 1127, 90, 12, Letters::medium, viewB() ? pinkText : CColor (60, 8, 30), Letters::centre);
}

void Panel::pointer (Ctx& c, double cx, double cy, double deg, double r0, double r1, double w, CColor colour, bool glow)
{
    const double a = deg * kPi / 180, sx = std::sin (a), sy = -std::cos (a);
    auto line = [&] (double extra, CColor k)
    {
        auto p = owned (c.createGraphicsPath());
        p->beginSubpath (cx + sx * r0, cy + sy * r0);  p->addLine (cx + sx * r1, cy + sy * r1);
        c.setFrameColor (k);  c.setLineWidth (w + extra);  c.drawGraphicsPath (p, CDrawContext::kPathStroked);
    };
    if (glow) { line (9, alpha (pinkLine, 0.10)); line (5.5, alpha (pinkLine, 0.18)); line (2.6, alpha (pinkLine, 0.35)); }
    else line (1.6, alpha (kBlackCColor, 0.35));
    line (0, colour);
}
void Panel::lamp (Ctx& c, double x, double y, double r, bool on)
{
    if (! on) return;                                                          // apagado ya está en la imagen
    for (int k = 5; k >= 1; --k) disc (c, x, y, r + k * 1.5, alpha (CColor (255, 70, 140), 0.07));
    disc (c, x, y, r, CColor (255, 92, 156));  disc (c, x - r * 0.15, y - r * 0.2, r * 0.5, alpha (white, 0.75));
}
void Panel::drawMeter (Ctx& c, double x, float value, float peak)
{
    auto top = [] (float g) { return std::clamp ((int) std::ceil ((gainToDb (g) + 45.0f) / 45.0f * 16.0f), 0, 16); };
    const int n = top (value), h = top (peak);
    for (int i = 0; i < 16; ++i)                                               // 0 = abajo
    {
        if (i >= n && ! (h > 0 && i == h - 1)) continue;
        const double y = 552.7 + (15 - i) * 9.775;
        const CColor k = i >= 13 ? CColor (255, 62, 70) : i == 12 ? CColor (255, 92, 176) : i >= 9 ? CColor (255, 205, 76) : CColor (74, 226, 82);
        roundFill (c, x - 9.2, y - 5, x + 9.2, y + 5, 3, alpha (k, 0.16));
        roundFill (c, x - 7.3, y - 3, x + 7.3, y + 3, 1.1, k);
        fill (c, x - 5.6, y - 1.8, x + 5.6, y - 0.4, alpha (kWhiteCColor, 0.38));
    }
}

void Panel::drawControls (Ctx& c)
{
    const bool b = viewB();
    const auto& v = getViewSize();
    const CColor mark = b ? CColor (255, 178, 208) : CColor (246, 246, 248);

    if (hot.kind == Kind::analyze || held.kind == Kind::analyze) roundFill (c, 563, 455, 781, 491, 6, held.kind == Kind::analyze ? alpha (kBlackCColor, 0.16) : alpha (white, b ? 0.10 : 0.28));

    const int mode = std::clamp ((int) spec (kMode).toPlain (shown[kMode]), 0, 2);
    if (auto& s = selector[b ? 1 : 0][mode])
    {
        // misma cuenta que en ensureSkin, en puntos de la ventana
        const double kx = v.getWidth() / W * pixelScale, ky = v.getHeight() / H * pixelScale;
        const int l = (int) std::floor ((modeX (b) - 52) * kx), t = (int) std::floor ((modeY - 52) * ky);
        const double fx = l / kx - (modeX (b) - 52), fy = t / ky - (modeY - 52);
        const double x = modeX (b) - 52 + std::max (0.0, fx + 1.0), y = modeY - 52 + std::max (0.0, fy + 1.0);
        c.drawBitmap (s, CRect (CPoint (x, y), CPoint (s->getWidth() * W / v.getWidth(), s->getHeight() * H / v.getHeight())));
    }
    pointer (c, modeX (b), modeY, modeAngle[mode], 13, 38, 5, mark, b);

    for (const auto& d : dials) pointer (c, d.x, d.y, -150 + 300 * shown[(size_t) d.id], d.p0, d.p1, d.w, mark, b);
    if (b)
    {
        const int voices = std::clamp ((int) (spec (kVoices).toPlain (shown[kVoices]) + 0.5), 1, 4);
        pointer (c, voicesX, voicesY, voiceAngle[voices - 1], 8, 19, 2.8, mark, true);
        if (shown[kChorus] > 0.5) { for (int k = 4; k >= 1; --k) roundFill (c, 811.4 - k * 1.6, 675.4 - k * 1.6, 824.8 + k * 1.6, 682.4 + k * 1.6, 2 + k * 1.4, alpha (CColor (255, 70, 140), 0.09)); roundFill (c, 811.4, 675.4, 824.8, 682.4, 2, CColor (255, 96, 160)); roundFill (c, 814, 677, 822.2, 680.4, 1.4, alpha (white, 0.75)); }
        lamp (c, 785, 705, 3.7, shown[kOctave] > 0.5);  lamp (c, 785, 721, 3.7, shown[kHarmony] > 0.5);
    }
    drawMeter (c, 1043.3, level[0], hold[0]);  drawMeter (c, 1087.3, level[1], hold[1]);
}

//============================================================================== Pantalla
void Panel::drawScreen (Ctx& c)
{
    const auto& p = harmony.progression;
    if (viewB()) { drawHeaderB (c); drawRoll (c); } else { drawHeaderA (c); drawGraph (c); }
    letters.draw (c, "KEY:", 861, 198.5, 24, Letters::regular, grey);
    letters.draw (c, keyName (p.keyRoot, p.keyMinor), 917, 198.5, 24, Letters::medium, pinkText, Letters::left, 6, pinkLine);
    const double bpmX = 1114 - letters.draw (c, "BPM", 1114, 198.5, 24, Letters::regular, grey, Letters::right) - 7;
    char t[16];  const float host = plugin.engine().telemetry.bpm.load(), bpm = p.source == 0 && host > 0 ? host : p.bpm;
    std::snprintf (t, sizeof t, std::abs (bpm - std::round (bpm)) < 0.06f ? "%.0f" : "%.1f", bpm);
    letters.draw (c, t, bpmX, 198.5, 24, Letters::medium, pinkText, Letters::right, 6, pinkLine);
    drawStatus (c);  drawKeyboard (c);
    if (p.count > 4)
    {   // más de cuatro acordes: puntos que dicen en qué página va
        const int pages = (p.count + 3) / 4;
        for (int i = 0; i < pages; ++i) disc (c, 841, 198.5 + (i - (pages - 1) * 0.5) * 7, 2.2, i == page() ? pinkLit : alpha (grey, 0.4));
    }
    if (dropGlow)
    {
        roundFill (c, 208, 168, 1136, 433, 8, alpha (CColor (20, 6, 14), 0.72));
        roundLine (c, 216, 176, 1128, 425, 8, 2.4, pinkLit);
        letters.draw (c, "DROP YOUR BEAT HERE", 672, 300, 34, Letters::medium, white, Letters::centre, 9, pinkLine);
    }
}
void Panel::drawHeaderA (Ctx& c)
{
    const auto& p = harmony.progression;
    static constexpr double left[] { 224, 375, 525, 675 }, right[] { 368, 518, 668, 819 };
    for (int i = 0; i < 4; ++i)
    {
        const int k = page() * 4 + i;
        if (k >= p.count) break;
        const bool on = k == segment, over = hot.kind == Kind::chord && hot.id == i;
        const double l = left[i] + 1, r = right[i] - 1, t = 181, b = 216;
        if (on)
        {
            for (int g = 5; g >= 1; --g) roundLine (c, l, t, r, b, 6, 2 + g * 2.4, alpha (CColor (240, 50, 120), 0.075));
            roundFill (c, l, t, r, b, 6, CColor (205, 52, 112));
            for (int g = 1; g <= 7; ++g) roundFill (c, l + g * 2.1, t + g * 1.7, r - g * 2.1, b - g * 1.7, 6, alpha (CColor (112, 58, 92), 0.17));
        }
        else if (over) roundFill (c, l, t, r, b, 6, alpha (pinkLine, 0.22));
        roundLine (c, l, t, r, b, 6, on ? 2.4 : 1.7, on ? CColor (255, 128, 180) : CColor (196, 66, 118));
        const auto name = chordName (p.seg[(size_t) k].chord, p.keyRoot, p.keyMinor, true);
        letters.draw (c, name, (l + r) / 2, 198.5, std::min (23.5, 23.5 * 128 / std::max (1.0, letters.width (name, 23.5, Letters::medium))), Letters::medium, on ? white : CColor (255, 178, 208), Letters::centre, on ? 4 : 0, pinkLine);
    }
}
void Panel::drawHeaderB (Ctx& c)
{
    const auto& p = harmony.progression;
    double total = 0, size = 24;  std::vector<std::string> names;
    for (int k = page() * 4; k < std::min (p.count, page() * 4 + 4); ++k) names.push_back (chordName (p.seg[(size_t) k].chord, p.keyRoot, p.keyMinor));
    const double label = letters.draw (c, "CHORD ANALYSIS:", 229, 198.5, 24, Letters::regular, grey) + 9;
    for (const auto& n : names) total += letters.width (n, size, Letters::medium);
    total += (double) (names.size() - 1) * 39;
    const double k = std::min (1.0, (828 - 229 - label) / total);
    double x = 229 + label;
    for (size_t i = 0; i < names.size(); ++i)
    {
        if (i > 0) { letters.draw (c, "\xe2\x86\x92", x + 8 * k, 197, 25 * k, Letters::regular, grey); x += 39 * k; }
        const bool on = page() * 4 + (int) i == segment;
        x += letters.draw (c, names[i], x, 198.5, size * k, Letters::medium, on ? CColor (255, 170, 206) : pinkText, Letters::left, on ? 8 : 5, pinkLine);
    }
}
void Panel::drawGraph (Ctx& c)
{
    constexpr double L = 222, R = 1122, T = 228, B = 376, M = 302;
    const CColor line = alpha (CColor (150, 170, 185), 0.30), frame = alpha (CColor (160, 180, 195), 0.55);
    fill (c, L, T, R, B, alpha (CColor (120, 150, 175), 0.05));
    static constexpr double decade[] { 30,40,50,60,70,80,90,100,200,300,400,500,600,700,800,900,1000,2000,3000,4000,5000,6000,7000,8000,9000,10000 };
    for (double f : decade) { const double x = L + (R - L) * std::log10 (f / 20) / 3; fill (c, x - 0.5, T, x + 0.5, B, f == 100 || f == 1000 || f == 10000 ? alpha (line, 0.46) : line); }
    struct Row { double y; const char* l; const char* r; };
    static constexpr Row rows[] { { 252, "-6 dB", "-6" }, { 277, "-12 dB", "-12" }, { 327, "-24 dB", "-24" }, { 352, "-36 dB", "-36" } };
    for (const auto& r : rows) { fill (c, 270, r.y - 0.5, 1094, r.y + 0.5, line); letters.draw (c, r.l, 267, r.y, 14, Letters::regular, dim, Letters::right); letters.draw (c, r.r, 1116, r.y, 14, Letters::regular, dim, Letters::right); }
    fill (c, L, M - 0.5, R, M + 0.5, line);

    const CRect clip (L + 1, T + 1, R - 1, B - 1);
    CRect old;  c.getClipRect (old);  CRect inner (clip);  inner.bound (old);
    if (! inner.isEmpty())
    {
        c.setClipRect (inner);
        // Silueta del beat analizado, mientras no entra señal
        if (! scope.hasSignal() && harmony.overview.valid)
        {
            auto p = owned (c.createGraphicsPath());
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < Overview::columns; ++i) { const int k = side == 0 ? i : Overview::columns - 1 - i; const double x = L + (R - L) * (k + 0.5) / Overview::columns, h = 1 + 50.0 * harmony.overview.peak[(size_t) k] / 255; const CPoint q (x, side == 0 ? M - h : M + h); if (side == 0 && i == 0) p->beginSubpath (q); else p->addLine (q); }
            p->closeSubpath();
            c.setFillColor (alpha (pinkLine, 0.42));  c.drawGraphicsPath (p);
        }
        auto wave = [&] (bool output, CColor k, double size)
        {
            auto p = owned (c.createGraphicsPath());
            constexpr int n = Scope::columns;
            auto bend = [] (float v) { return (v < 0 ? -1.0 : 1.0) * 68.0 * std::pow (std::min (1.0, (double) std::abs (v)), 0.75); };
            for (int i = 0; i < n; ++i) { const auto& q = scope.column (i); const CPoint a (L + (R - L) * (i + 0.5) / n, M - std::max (0.4, size * bend (output ? q.outHi : q.inHi))); if (i == 0) p->beginSubpath (a); else p->addLine (a); }
            for (int i = n - 1; i >= 0; --i) { const auto& q = scope.column (i); p->addLine (L + (R - L) * (i + 0.5) / n, M + std::max (0.4, -size * bend (output ? q.outLo : q.inLo))); }
            p->closeSubpath();
            c.setFillColor (k);  c.drawGraphicsPath (p);
        };
        wave (true, alpha (CColor (236, 62, 128), 0.90), 1.0);                      // rosa: lo que sale
        wave (false, alpha (CColor (255, 200, 222), 0.85), 0.6);                   // blanco: la voz que entra
        fill (c, L, M - 0.7, R, M + 0.7, CColor (255, 150, 190));

        auto y = [] (double db)                                                  // la misma escala que las etiquetas
        {
            static constexpr double at[][2] { { 6, 229 }, { 0, 234 }, { -6, 252 }, { -12, 277 }, { -24, 327 }, { -36, 352 }, { -60, 374 }, { -90, 384 } };
            if (db >= 6) return 229.0;
            for (int i = 1; i < 8; ++i) if (db >= at[i][0]) return at[i][1] + (db - at[i][0]) / (at[i - 1][0] - at[i][0]) * (at[i - 1][1] - at[i][1]);
            return 384.0;
        };
        auto curve = [&] (const std::array<float, Scope::points>& s, CColor k, double under)
        {
            auto p = owned (c.createGraphicsPath());
            auto at = [&] (int i) { return CPoint (L + (R - L) * i / (Scope::points - 1.0), y (s[(size_t) i])); };
            p->beginSubpath (at (0));
            for (int i = 1; i + 1 < Scope::points; ++i) { const auto a = at (i), b = at (i + 1); const CPoint mid ((a.x + b.x) / 2, (a.y + b.y) / 2), from = p->getCurrentPosition(); p->addBezierCurve (CPoint (from.x + (a.x - from.x) * 2 / 3, from.y + (a.y - from.y) * 2 / 3), CPoint (mid.x + (a.x - mid.x) * 2 / 3, mid.y + (a.y - mid.y) * 2 / 3), mid); }
            p->addLine (at (Scope::points - 1));
            if (under > 0) { c.setFrameColor (alpha (k, under)); c.setLineWidth (5); c.drawGraphicsPath (p, CDrawContext::kPathStroked); }
            c.setFrameColor (k);  c.setLineWidth (1.7);  c.drawGraphicsPath (p, CDrawContext::kPathStroked);
        };
        if (scope.hasSignal()) { curve (scope.specIn, CColor (255, 216, 232), 0); curve (scope.specOut, CColor (255, 84, 150), 0.22); }
        c.setClipRect (old);
    }
    fill (c, L, T, R, T + 1.4, frame); fill (c, L, B - 1.4, R, B, frame); fill (c, L, T, L + 1.4, B, frame); fill (c, R - 1.4, T, R, B, frame);
}
void Panel::drawRoll (Ctx& c)
{
    constexpr double T = 228, H1 = 260, B = 376;
    const auto& p = harmony.progression;
    const CColor line = alpha (CColor (150, 170, 185), 0.20), frame = alpha (CColor (160, 180, 195), 0.55);
    static constexpr double x[] { 222, 447, 672, 897, 1122 };
    fill (c, 222, T, 1122, H1, alpha (CColor (120, 150, 175), 0.14));
    for (double y = 268.5; y < B - 3; y += 9) fill (c, 222, y, 1122, y + 0.8, alpha (line, 0.13));
    for (int i = 0; i < 4; ++i) for (int q = 1; q < 4; ++q) fill (c, x[i] + q * 56.25 - 0.4, H1, x[i] + q * 56.25 + 0.4, B, line);

    // Una fila por nota del pentagrama; si la página no cabe, se aprieta
    std::array<std::array<int, 4>, 4> notes {}, step {};  std::array<int, 4> count {};
    int low = 99, high = -99;
    for (int i = 0; i < 4 && page() * 4 + i < p.count; ++i)
    {
        count[(size_t) i] = voicing (p.seg[(size_t) (page() * 4 + i)].chord, notes[(size_t) i]);
        for (int k = 0; k < count[(size_t) i]; ++k) { const int s = staffStep (notes[(size_t) i][(size_t) k], p.keyRoot, p.keyMinor); step[(size_t) i][(size_t) k] = s; low = std::min (low, s); high = std::max (high, s); }
    }
    const int c3 = staffStep (48, 0, false);
    double pitch = 9, origin = 327;                                             // C3 en y = 327, como en la imagen
    if (high > low && (origin - (high - c3) * pitch < 270 || origin + (c3 - low) * pitch > 367)) { pitch = std::min (9.0, 94.0 / (high - low)); origin = 366 - (c3 - low) * pitch; }
    for (int i = 0; i < 4; ++i)
    {
        const int k = page() * 4 + i;
        if (k >= p.count) break;
        const bool on = k == segment, over = hot.kind == Kind::chord && hot.id == i;
        if (on || over) fill (c, x[i], T, x[i + 1], H1, alpha (pinkLine, on ? 0.22 : 0.12));
        letters.draw (c, chordName (p.seg[(size_t) k].chord, p.keyRoot, p.keyMinor), (x[i] + x[i + 1]) / 2, 244.5, 21, Letters::regular, on ? pale : CColor (222, 226, 232), Letters::centre);
        for (int n = 0; n < count[(size_t) i]; ++n)
        {
            const double y = origin - (step[(size_t) i][(size_t) n] - c3) * pitch, half = std::min (3.6, pitch * 0.40);
            const auto name = noteName (notes[(size_t) i][(size_t) n], p.keyRoot, p.keyMinor);
            const double w = letters.draw (c, name, x[i] + 5.5, y, std::min (14.0, pitch * 1.56), Letters::regular, CColor (204, 210, 218));
            const double l = x[i] + 5.5 + w + 6, r = x[i + 1] - 3.5;
            const bool strong = n == 0 || n == 2;                               // fundamental y quinta, más brillantes
            if (strong) for (int g = 3; g >= 1; --g) roundFill (c, l - g * 1.3, y - half - g * 1.3, r + g * 1.3, y + half + g * 1.3, half + g, alpha (CColor (240, 50, 120), on ? 0.17 : 0.09));
            roundFill (c, l, y - half, r, y + half, half * 0.8, strong ? (on ? CColor (255, 128, 178) : CColor (238, 92, 148)) : (on ? CColor (196, 82, 128) : CColor (158, 70, 110)));
        }
    }
    for (int i = 1; i < 4; ++i) fill (c, x[i] - 0.7, T, x[i] + 0.7, B, frame);
    fill (c, 222, H1 - 0.7, 1122, H1 + 0.7, frame);
    fill (c, 222, T, 1122, T + 1.4, frame); fill (c, 222, B - 1.4, 1122, B, frame); fill (c, 222, T, 223.4, B, frame); fill (c, 1120.6, T, 1122, B, frame);
    if (p.count > 0)
    {
        const double at = x[segment % 4] + 1.5 + phase * 222;
        fill (c, at - 4, H1, at + 4, B, alpha (pinkLine, 0.16));  fill (c, at - 2.2, H1, at + 2.2, B, alpha (pinkLine, 0.3));  fill (c, at - 0.9, H1, at + 0.9, B, CColor (255, 176, 206));
    }
}
void Panel::drawStatus (Ctx& c)
{
    using S = AnalysisJob::State;
    std::string t;  bool on = true;
    const auto& p = harmony.progression;
    if (! message.empty()) t = message;
    else if (failTicks > 0) t = "NO CHORDS FOUND";
    else if (state == S::loading) t = "LOADING...";
    else if (state == S::analysing) t = "ANALYZING " + std::to_string (percent) + "%";
    else if (state == S::listening) t = plugin.engine().telemetry.sidechain ? "LISTENING " + std::to_string (percent) + " s" : "WAITING FOR BEAT";
    else if (midi) t = "MIDI CHORDS";
    else if (p.source == 0) { t = "DEFAULT CHORDS"; on = false; }
    else if (p.confidence < 0.25f) t = "CHECK CHORDS";
    else t = "ANALYST ACTIVE";
    if (on) { for (int k = 4; k >= 1; --k) disc (c, 233, 405, 6 + k * 1.7, alpha (CColor (255, 60, 130), 0.07)); disc (c, 233, 405, 6, CColor (255, 88, 152)); disc (c, 232, 403.8, 2.6, alpha (white, 0.55)); }
    else disc (c, 233, 405, 6, CColor (104, 48, 72));
    letters.draw (c, t, 249, 405.5, std::min (16.0, 16.0 * 150 / std::max (1.0, letters.width (t, 16, Letters::regular))), Letters::regular, CColor (192, 200, 208));
}
void Panel::drawKeyboard (Ctx& c)
{
    // 46 teclas blancas desde C1; las que suenan se encienden
    constexpr double L = 406, T = 387.5, B = 423, w = 714.0 / 46;
    static constexpr int semis[] { 0, 2, 4, 5, 7, 9, 11 };
    auto lit = [&] (int m) { return m >= 0 && m < 128 && ((m < 64 ? lo : hi) >> (m & 63) & 1) != 0; };
    const double bw = w * 0.60, bh = 23;
    for (int pass = 0; pass < 2; ++pass)                                          // primero los halos, luego las teclas
        for (int i = 0; i < 46; ++i)
        {
            const int s = i % 7, m = 24 + i / 7 * 12 + semis[s];
            const double l = L + i * w + 0.7, r = l + w - 1.4;
            const bool sharpLeft = s != 0 && s != 3, sharpRight = s != 2 && s != 6;
            const double il = sharpLeft ? L + i * w + bw * 0.5 + 0.7 : l, ir = sharpRight && i < 45 ? L + (i + 1) * w - bw * 0.5 - 0.7 : r;
            const bool on = lit (m), sharpOn = sharpRight && i < 45 && lit (m + 1);
            if (pass == 0)
            {
                if (on) for (int g = 4; g >= 1; --g) roundFill (c, l - g * 1.6, T - g * 1.6, r + g * 1.6, B + g * 1.6, 2 + g, alpha (CColor (255, 50, 125), 0.09));
                continue;
            }
            auto p = owned (c.createGraphicsPath());
            p->beginSubpath (il, T);  p->addLine (ir, T);  p->addLine (ir, T + bh);  p->addLine (r, T + bh);  p->addLine (r, B - 1);  p->addLine (r - 1, B);  p->addLine (l + 1, B);  p->addLine (l, B - 1);  p->addLine (l, T + bh);  p->addLine (il, T + bh);  p->closeSubpath();
            c.setFillColor (on ? CColor (255, 150, 194) : CColor (100, 72, 88));  c.drawGraphicsPath (p);
            if (on) fill (c, il + 1.4, T + 1.4, ir - 1.4, B - 6, alpha (white, 0.42));
            if (sharpOn)
            {
                const double x = L + (i + 1) * w;
                for (int g = 3; g >= 1; --g) roundFill (c, x - bw / 2 - g * 1.4, T - g * 1.4, x + bw / 2 + g * 1.4, T + bh + g * 1.4, 2 + g, alpha (CColor (255, 50, 125), 0.10));
                roundFill (c, x - bw / 2 + 0.4, T, x + bw / 2 - 0.4, T + bh - 1.2, 1, CColor (244, 92, 156));
            }
        }
}

//============================================================================== Ratón
Panel::Zone Panel::zoneAt (CPoint p) const
{
    const bool b = viewB();
    auto in = [&] (double l, double t, double r, double bt) { return p.x >= l && p.x <= r && p.y >= t && p.y <= bt; };
    auto near = [&] (double x, double y, double r) { return std::hypot (p.x - x, p.y - y) <= r; };
    for (const auto& d : dials) if (near (d.x, d.y, d.r + (d.r > 40 ? 6 : 2))) return { Kind::knob, d.id };
    const double mx = modeX (b);
    if (near (mx, modeY, 46)) return { Kind::selector, -1 };
    if (b)
    {
        if (in (860, 558, 897, 578)) return { Kind::selector, 0 };
        if (in (898, 540, 946, 560)) return { Kind::selector, 1 };
        if (in (941, 560, 988, 578)) return { Kind::selector, 2 };
        if (near (voicesX, voicesY, 21)) return { Kind::voices, 0 };
        if (in (781, 586, 795, 603)) return { Kind::voices, 1 };
        if (in (797, 569, 814, 588)) return { Kind::voices, 2 };
        if (in (821, 569, 838, 588)) return { Kind::voices, 3 };
        if (in (840, 586, 855, 603)) return { Kind::voices, 4 };
        if (in (790, 637, 846, 692)) return { Kind::toggle, kChorus };
        if (in (778, 696, 866, 712.5)) return { Kind::toggle, kOctave };
        if (in (778, 713, 866, 729)) return { Kind::toggle, kHarmony };
    }
    else
    {
        if (in (796, 558, 846, 578)) return { Kind::selector, 0 };
        if (in (847, 540, 899, 562)) return { Kind::selector, 1 };
        if (in (902, 558, 957, 578)) return { Kind::selector, 2 };
    }
    if (in (926, 34, 1058, 82)) return { Kind::ab, -1 };
    if (in (514, 26, 832, 92)) return { Kind::title, -1 };
    if (in (562, 454, 782, 492)) return { Kind::analyze, -1 };
    for (int i = 0; i < 4 && page() * 4 + i < harmony.progression.count; ++i)
        if (b ? in (222 + i * 225, 228, 447 + i * 225, 376) : in (224 + i * 150.3, 180, 368 + i * 150.3, 217)) return { Kind::chord, i };
    return {};
}
std::string Panel::help (Zone z) const
{
    auto value = [&] (int id) { return upper (spec (id).title) + " " + paramText (id, shown[(size_t) id]); };
    switch (z.kind)
    {
        case Kind::knob: return value (z.id);
        case Kind::selector: return z.id < 0 ? value (kMode) : std::string ("MODE ") + spec (kMode).names[z.id];
        case Kind::voices: return value (kVoices);
        case Kind::toggle: return value (z.id);
        case Kind::ab: return viewB() ? "GO TO VIEW A" : "GO TO VIEW B";
        case Kind::title: return "SOUNDS & OPTIONS";
        case Kind::analyze: return "LOAD OR LISTEN";
        case Kind::chord: return plugin.engine().telemetry.playing ? "SET CHORD TO NOW" : "HOLD THIS CHORD";
        case Kind::none: break;
    }
    return {};
}
void Panel::say (const std::string& t, int ticks) { message = t; messageTicks = ticks; touchScreen(); }
void Panel::set (int id, double n)
{
    n = std::clamp (n, 0.0, 1.0);
    plugin.setParamNormalized ((Steinberg::Vst::ParamID) id, n);
    plugin.performEdit ((Steinberg::Vst::ParamID) id, plugin.normal (id));
}
void Panel::onMouseDownEvent (MouseDownEvent& e)
{
    const auto p = toPanel (e.mousePosition);
    const auto z = zoneAt (p);
    if (z.kind == Kind::none) return;
    e.consumed = true;
    if (e.buttonState.isRight())
    {
        e.ignoreFollowUpMoveAndUpEvents (true);
        const int id = z.kind == Kind::knob || z.kind == Kind::toggle ? z.id : z.kind == Kind::selector ? (int) kMode : z.kind == Kind::voices ? (int) kVoices : -1;
        const auto at = e.mousePosition;
        if (z.kind == Kind::chord) later ([this, i = page() * 4 + z.id] { chordMenu (i); });
        else if (id >= 0 && host.parameterMenu) later ([this, id, at] { host.parameterMenu (id, at.x, at.y); });
        return;
    }
    if (! e.buttonState.isLeft()) return;
    held = z;  last = p;  travelled = 0;
    const int id = z.kind == Kind::selector ? (int) kMode : z.kind == Kind::voices ? (int) kVoices : z.id;
    switch (z.kind)
    {
        case Kind::knob:
            if (e.clickCount == 2 || e.modifiers.has (ModifierKey::Control)) { plugin.edit (id, spec (id).toNormal (spec (id).def)); held = {}; say (upper (spec (id).title) + " " + paramText (id, plugin.normal (id)), 40); return; }
            grabbed = plugin.normal (id);  plugin.beginEdit ((Steinberg::Vst::ParamID) id);  editing = true;
            break;
        case Kind::selector: if (z.id >= 0) { plugin.edit (kMode, z.id * 0.5); held = {}; } else grabbed = plugin.normal (kMode); break;
        case Kind::voices: if (z.id > 0) { plugin.edit (kVoices, (z.id - 1) / 3.0); held = {}; } else grabbed = plugin.normal (kVoices); break;
        case Kind::toggle: plugin.edit (id, plugin.normal (id) > 0.5 ? 0 : 1); held = {}; break;
        case Kind::ab: plugin.edit (kView, viewB() ? 0 : 1); held = {}; break;
        case Kind::chord: chooseChord (page() * 4 + z.id); held = {}; break;
        case Kind::title: held = {}; e.ignoreFollowUpMoveAndUpEvents (true); later ([this] { titleMenu(); }); break;
        case Kind::analyze: held = {}; e.ignoreFollowUpMoveAndUpEvents (true); later ([this] { analyzeMenu(); }); break;
        case Kind::none: break;
    }
    if (z.kind != Kind::title && z.kind != Kind::analyze && z.kind != Kind::chord) { for (int i = 0; i < kParamCount; ++i) if (i != kView) shown[(size_t) i] = plugin.normal (i); say (help (z), 60); touch (140, 530, 1200, 745); }
}
void Panel::onMouseMoveEvent (MouseMoveEvent& e)
{
    const auto p = toPanel (e.mousePosition);
    if (held.kind != Kind::none && e.buttonState.isLeft())
    {
        const double d = (p.x - last.x) - (p.y - last.y);
        last = p;  travelled += std::abs (d);  e.consumed = true;
        if (held.kind == Kind::knob) dragTo (d / (e.modifiers.has (ModifierKey::Shift) ? 2200.0 : 220.0));
        else if (held.kind == Kind::selector || held.kind == Kind::voices) dragTo (d / 130.0);
        return;
    }
    const auto z = zoneAt (p);
    if (! (z == hot))
    {
        const auto was = hot;  hot = z;
        if (auto* f = getFrame()) f->setCursor (z.kind == Kind::none ? kCursorDefault : z.kind == Kind::knob ? kCursorVSize : kCursorHand);
        const auto h = help (z);
        if (h.empty()) { if (messageTicks > 0) { message.clear(); messageTicks = 0; touchScreen(); } } else say (h, 75);
        for (auto k : { was.kind, z.kind }) { if (k == Kind::title || k == Kind::ab) touch (510, 20, 1062, 96); if (k == Kind::analyze) touch (560, 450, 785, 495); }
    }
}
void Panel::dragTo (double amount)
{
    grabbed = std::clamp (grabbed + amount, 0.0, 1.0);
    const int id = held.kind == Kind::knob ? held.id : held.kind == Kind::selector ? (int) kMode : (int) kVoices;
    if (held.kind == Kind::knob)
    {
        double v = grabbed;
        if (spec (id).min < 0 && std::abs (v - 0.5) < 0.006) v = 0.5;          // el centro engancha
        set (id, v);
    }
    else
    {
        if (travelled < 6) return;
        const int steps = spec (id).steps;
        const double v = std::round (grabbed * steps) / steps;
        if (v != plugin.normal (id)) plugin.edit (id, v);
    }
    shown[(size_t) id] = plugin.normal (id);
    say (help (held), 60);
    touch (140, 530, 1200, 745);
}
void Panel::onMouseUpEvent (MouseUpEvent& e)
{
    if (held.kind == Kind::none) return;
    e.consumed = true;
    if (held.kind == Kind::knob && editing) plugin.endEdit ((Steinberg::Vst::ParamID) held.id);
    // un clic sin arrastrar pasa a la siguiente posición
    if (held.kind == Kind::selector && travelled < 6) plugin.edit (kMode, std::fmod (std::round (plugin.normal (kMode) * 2) + 1, 3) / 2);
    if (held.kind == Kind::voices && travelled < 6) plugin.edit (kVoices, std::fmod (std::round (plugin.normal (kVoices) * 3) + 1, 4) / 3);
    editing = false;  held = {};
}
void Panel::onMouseCancelEvent (MouseCancelEvent& e)
{
    if (held.kind == Kind::knob && editing) plugin.endEdit ((Steinberg::Vst::ParamID) held.id);
    editing = false;  held = {};  e.consumed = true;
}
void Panel::onMouseExitEvent (MouseExitEvent& e)
{
    if (hot.kind != Kind::none) { hot = {}; invalid(); }
    if (auto* f = getFrame()) f->setCursor (kCursorDefault);
    e.consumed = true;
}
void Panel::onMouseWheelEvent (MouseWheelEvent& e)
{
    const auto z = zoneAt (toPanel (e.mousePosition));
    const int id = z.kind == Kind::knob ? z.id : z.kind == Kind::selector ? (int) kMode : z.kind == Kind::voices ? (int) kVoices : -1;
    if (id < 0 || e.deltaY == 0) return;
    e.consumed = true;
    const int steps = spec (id).steps;
    const double v = steps > 0 ? plugin.normal (id) + (e.deltaY > 0 ? 1.0 : -1.0) / steps : plugin.normal (id) + e.deltaY * (e.modifiers.has (ModifierKey::Shift) ? 0.004 : 0.02);
    plugin.edit (id, std::clamp (v, 0.0, 1.0));
    shown[(size_t) id] = plugin.normal (id);  say (help (z), 60);  touch (140, 530, 1200, 745);
}

//============================================================================== Acciones
void Panel::later (std::function<void()> f)
{
    auto* frame = getFrame();
    if (frame != nullptr && frame->inEventProcessing()) { auto keep = shared (this); frame->doAfterEventProcessing ([keep, f = std::move (f)] { f(); }); }
    else f();
}
void Panel::popup (SharedPointer<COptionMenu> m, double x, double y)
{
    if (auto* f = getFrame()) { const auto r = fromPanel (x, y, x, y); m->popup (f, r.getTopLeft()); }
}
namespace
{
void item (COptionMenu& m, const std::string& title, std::function<void()> action, bool ticked = false, bool enabled = true)
{
    auto* i = new CCommandMenuItem (CCommandMenuItem::Desc (UTF8String (title)));
    i->setActions ([action = std::move (action)] (CCommandMenuItem*) { action(); });
    i->setChecked (ticked);  i->setEnabled (enabled);
    m.addEntry (i);
}
}
void Panel::acceptFile (const std::string& path) { plugin.job().analyseFile (path); say ("LOADING...", 20); }
void Panel::setDropGlow (bool on) { dropGlow = on; touchScreen(); }
SharedPointer<IDropTarget> Panel::getDropTarget() { return owned<IDropTarget> (new Drop (*this)); }
void Panel::openFile()
{
    if (auto s = owned (CNewFileSelector::create (getFrame(), CNewFileSelector::kSelectFile)))
    {
        s->setTitle ("VOX-SYTH: choose a song or beat");
        s->addFileExtension (CFileExtension ("WAV audio", "wav", "audio/wav"));
        s->addFileExtension (CFileExtension ("MP3 audio", "mp3", "audio/mpeg"));
        s->addFileExtension (CFileExtension ("FLAC audio", "flac", "audio/flac"));
        s->addFileExtension (CNewFileSelector::getAllFilesExtension());
        auto keep = shared (this);
        s->run ([this, keep] (CNewFileSelector* r) { if (r->getNumSelectedFiles() > 0) acceptFile (r->getSelectedFile (0)); });
    }
}
void Panel::analyzeMenu()
{
    auto m = makeOwned<COptionMenu>();
    item (*m, "Load a song or beat (WAV, MP3, FLAC)...", [this] { openFile(); });
    const bool on = plugin.job().state() == AnalysisJob::State::listening;
    if (on) item (*m, "Stop listening", [this] { plugin.job().listen (false); });
    else item (*m, plugin.sidechainConnected() ? "Listen to the sidechain" : "Listen to the sidechain (send the beat to it first)", [this] { plugin.job().listen (true); }, false, plugin.sidechainConnected());
    m->addSeparator();
    item (*m, "Use the default chords", [this] { plugin.job().listen (false); plugin.adopt (defaultProgression(), {}); plugin.markDirty(); }, harmony.progression.source == 0);
    popup (m, 600, 492);
}
void Panel::titleMenu()
{
    auto m = makeOwned<COptionMenu>();
    auto title = [&] (const char* t) { auto* i = m->addEntry (UTF8String (t)); i->setIsTitle (true); i->setEnabled (false); };
    title ("Sounds");
    for (const auto& f : factorySounds())
        item (*m, f.name, [this, f]
        {
            const std::pair<int, double> v[] { { kMix, f.mix }, { kFormant, f.formant }, { kGlue, f.glue }, { kMode, f.mode }, { kVoices, f.voices }, { kChorus, f.chorus }, { kOctave, f.octave }, { kHarmony, f.harmony } };
            for (const auto& [id, plain] : v) plugin.edit (id, spec (id).toNormal (plain));
            say (upper (f.name), 60);
        });
    m->addSeparator();
    item (*m, "Follow the melody of the voice", [this] { plugin.edit (kFollow, plugin.normal (kFollow) > 0.5 ? 0 : 1); }, plugin.normal (kFollow) > 0.5);
    item (*m, "Bypass", [this] { plugin.edit (kBypass, plugin.normal (kBypass) > 0.5 ? 0 : 1); invalid(); }, plugin.normal (kBypass) > 0.5);
    m->addSeparator();
    title ("Window size");
    for (int s : { 60, 75, 85, 100, 125, 150 }) item (*m, std::to_string (s) + " %", [this, s] { if (host.resize) host.resize (s / 100.0); }, std::abs (plugin.uiScale - s / 100.0f) < 0.02f);
    m->addSeparator();
    title ("VOX-SYTH " VOX_VERSION " - THE HEADQUARTERS");
    popup (m, 560, 92);
}
void Panel::chordMenu (int index)
{
    if (index < 0 || index >= harmony.progression.count) return;
    static const char* const kinds[] { "major", "minor (m)", "seventh (7)", "maj7", "m7" };
    auto change = [this] (std::function<void (Progression&)> f) { auto p = plugin.harmony().progression; f (p); if (p.source == 0) p.source = 1; p.confidence = 1; plugin.adopt (p); plugin.markDirty(); };
    const auto now = harmony.progression.seg[(size_t) index];
    auto m = makeOwned<COptionMenu>();
    auto notes = makeOwned<COptionMenu>(), types = makeOwned<COptionMenu>(), length = makeOwned<COptionMenu>();
    for (int r = 0; r < 12; ++r) item (*notes, noteName (48 + r, harmony.progression.keyRoot, harmony.progression.keyMinor, false), [change, index, r] { change ([=] (Progression& p) { if (index < p.count) p.seg[(size_t) index].chord.root = (int8_t) r; }); }, now.chord.root == r);
    for (int q = 0; q < kQualities; ++q) item (*types, kinds[q], [change, index, q] { change ([=] (Progression& p) { if (index < p.count) p.seg[(size_t) index].chord.quality = (Quality) q; }); }, (int) now.chord.quality == q);
    for (int b : { 1, 2, 3, 4, 8 }) item (*length, std::to_string (b) + (b == 1 ? " beat" : " beats"), [change, index, b] { change ([=] (Progression& p) { if (index < p.count) p.seg[(size_t) index].beats = (float) b; }); }, now.beats == (float) b);
    m->addEntry (notes, "Root");  m->addEntry (types, "Type");  m->addEntry (length, "Length");
    m->addSeparator();
    item (*m, "Duplicate", [change, index] { change ([=] (Progression& p) { if (p.count < kMaxSegments && index < p.count) { for (int i = p.count; i > index; --i) p.seg[(size_t) i] = p.seg[(size_t) i - 1]; ++p.count; } }); }, false, harmony.progression.count < kMaxSegments);
    item (*m, "Remove", [change, index] { change ([=] (Progression& p) { if (p.count > 1 && index < p.count) { for (int i = index; i + 1 < p.count; ++i) p.seg[(size_t) i] = p.seg[(size_t) i + 1]; --p.count; } }); }, false, harmony.progression.count > 1);
    popup (m, 236 + (index % 4) * (viewB() ? 225 : 150), viewB() ? 260 : 217);
}
void Panel::chooseChord (int index)
{
    auto& e = plugin.engine();
    if (! e.telemetry.playing) { e.manual = index; say ("HOLDING " + upper (chordName (harmony.progression.seg[(size_t) index].chord, harmony.progression.keyRoot, harmony.progression.keyMinor).substr (0, 1)) + chordName (harmony.progression.seg[(size_t) index].chord, harmony.progression.keyRoot, harmony.progression.keyMinor).substr (1), 60); plugin.markDirty(); return; }
    // En marcha: este acorde pasa a empezar en el compás actual
    auto p = plugin.harmony().progression;
    const double beat = e.telemetry.beat, host = e.telemetry.bpm;
    const double scale = host > 0 && p.bpm > 0 ? std::exp2 (-std::round (std::log2 (host / p.bpm))) : 1.0;
    double bar = std::floor (beat / 4) * 4, before = 0;
    if (beat - bar > 3.5) bar += 4;                                             // clic un poco antes del cambio
    for (int i = 0; i < index; ++i) before += p.seg[(size_t) i].beats;
    p.anchor = bar - before / scale;
    plugin.adopt (p);  plugin.markDirty();  say ("CHORDS ALIGNED", 60);
}
} // namespace vox
