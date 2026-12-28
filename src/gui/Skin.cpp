#include "Skin.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include <algorithm>
#include <cmath>
#include <mutex>

#if defined(__GNUC__) || defined(__clang__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
 #pragma warning (push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../external/stb_image.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../external/stb_truetype.h"
#if defined(__GNUC__) || defined(__clang__)
 #pragma GCC diagnostic pop
#elif defined(_MSC_VER)
 #pragma warning (pop)
#endif

namespace vox::assets
{
#define VOX_ASSET(n) extern const unsigned char n[]; extern const std::size_t n##_size;
VOX_ASSET (bg_a) VOX_ASSET (bg_b) VOX_ASSET (mode_a) VOX_ASSET (mode_b) VOX_ASSET (font_regular) VOX_ASSET (font_medium)
}

namespace vox
{
using namespace VSTGUI;

static Picture decode (const unsigned char* d, size_t n)
{
    Picture p;  int c = 0;
    if (auto* px = stbi_load_from_memory (d, (int) n, &p.w, &p.h, &c, 4)) { p.rgba.assign (px, px + (size_t) p.w * (size_t) p.h * 4); stbi_image_free (px); }
    return p;
}
Skin::Skin()
{
    picture[bgA] = decode (assets::bg_a, assets::bg_a_size);      picture[bgB] = decode (assets::bg_b, assets::bg_b_size);
    picture[modeA] = decode (assets::mode_a, assets::mode_a_size);  picture[modeB] = decode (assets::mode_b, assets::mode_b_size);
}
std::shared_ptr<const Skin> Skin::shared()
{
    static std::mutex m;  static std::weak_ptr<const Skin> alive;
    const std::lock_guard<std::mutex> l (m);
    auto s = alive.lock();
    if (! s) { s = std::make_shared<const Skin>(); alive = s; }
    return s;
}

namespace
{
struct Span { int first = 0; std::vector<float> w; };
/** Pesos por área al reducir; bicúbico suave al ampliar. */
std::vector<Span> spans (double from, double len, int out, int limit)
{
    std::vector<Span> r ((size_t) out);
    const double k = len / out;
    for (int i = 0; i < out; ++i)
    {
        auto& s = r[(size_t) i];  double sum = 0;
        if (k >= 1)
        {
            const double a = from + i * k, b = a + k;
            s.first = (int) std::floor (a);
            for (int j = s.first; j < b - 1e-9; ++j) { const double c = std::min (b, j + 1.0) - std::max (a, (double) j); s.w.push_back ((float) c); sum += c; }
        }
        else
        {
            const double c = from + (i + 0.5) * k - 0.5;  s.first = (int) std::floor (c) - 1;
            for (int j = 0; j < 4; ++j) { const double t = std::abs (s.first + j - c), v = t < 1 ? 1.5 * t * t * t - 2.5 * t * t + 1 : t < 2 ? -0.5 * t * t * t + 2.5 * t * t - 4 * t + 2 : 0; s.w.push_back ((float) v); sum += v; }
        }
        for (auto& v : s.w) v /= (float) sum;
        // recorta por los bordes acumulando en el último píxel válido
        while (! s.w.empty() && s.first < 0) { if (s.w.size() > 1) s.w[1] += s.w[0]; else break; s.w.erase (s.w.begin()); ++s.first; }
        while (s.w.size() > 1 && s.first + (int) s.w.size() > limit) { s.w[s.w.size() - 2] += s.w.back(); s.w.pop_back(); }
        s.first = std::clamp (s.first, 0, limit - 1);
    }
    return r;
}
}

SharedPointer<CBitmap> Skin::render (Id id, double x, double y, double w, double h, int pw, int ph, double scale) const
{
    const auto& p = picture[id];
    if (! p.ok() || pw < 1 || ph < 1) return nullptr;
    const auto sx = spans (x * p.w, w * p.w, pw, p.w), sy = spans (y * p.h, h * p.h, ph, p.h);
    const int y0 = sy.front().first, y1 = sy.back().first + (int) sy.back().w.size();
    std::vector<float> mid ((size_t) pw * (size_t) (y1 - y0) * 3);
    for (int r = y0; r < y1; ++r)
    {
        const auto* src = &p.rgba[(size_t) r * (size_t) p.w * 4];  auto* o = &mid[(size_t) (r - y0) * (size_t) pw * 3];
        for (int c = 0; c < pw; ++c, o += 3)
        {
            const auto& s = sx[(size_t) c];  float a[3] {};
            for (size_t k = 0; k < s.w.size(); ++k) { const auto* q = src + ((size_t) s.first + k) * 4; for (int j = 0; j < 3; ++j) a[j] += s.w[k] * q[j]; }
            o[0] = a[0]; o[1] = a[1]; o[2] = a[2];
        }
    }
    auto bmp = makeOwned<CBitmap> (CPoint (pw / scale, ph / scale), scale);
    auto platform = bmp->getPlatformBitmap();
    if (! platform) return nullptr;
    auto lock = platform->lockPixels (true);
    if (! lock) return nullptr;
    int R = 0, G = 1, B = 2, A = 3;
    switch (lock->getPixelFormat())
    {
        case IPlatformBitmapPixelAccess::kARGB: A = 0; R = 1; G = 2; B = 3; break;
        case IPlatformBitmapPixelAccess::kRGBA: break;
        case IPlatformBitmapPixelAccess::kABGR: A = 0; B = 1; G = 2; R = 3; break;
        case IPlatformBitmapPixelAccess::kBGRA: B = 0; G = 1; R = 2; A = 3; break;
    }
    const auto size = platform->getSize();
    const int ow = std::min (pw, (int) size.x), oh = std::min (ph, (int) size.y);
    std::vector<float> line ((size_t) pw * 3);
    for (int r = 0; r < oh; ++r)
    {
        std::fill (line.begin(), line.end(), 0.0f);
        const auto& s = sy[(size_t) r];
        for (size_t k = 0; k < s.w.size(); ++k) { const float g = s.w[k]; const auto* q = &mid[(size_t) (s.first - y0 + (int) k) * (size_t) pw * 3]; for (size_t c = 0; c < line.size(); ++c) line[c] += g * q[c]; }
        auto* d = lock->getAddress() + (size_t) r * lock->getBytesPerRow();
        for (int c = 0; c < ow; ++c, d += 4)
        {
            auto put = [&] (int at, float v) { d[at] = (unsigned char) std::clamp (v + 0.5f, 0.0f, 255.0f); };
            put (R, line[(size_t) c * 3]);  put (G, line[(size_t) c * 3 + 1]);  put (B, line[(size_t) c * 3 + 2]);  d[A] = 255;
        }
    }
    return bmp;
}

//============================================================================== Letras
struct Letters::Font { stbtt_fontinfo info {}; float em = 1, cap = 0.711f; };
Letters::Letters()
{
    const unsigned char* data[] { assets::font_regular, assets::font_medium };
    for (int i = 0; i < 2; ++i)
    {
        font[i] = std::make_unique<Font>();
        stbtt_InitFont (&font[i]->info, data[i], 0);
        font[i]->em = stbtt_ScaleForMappingEmToPixels (&font[i]->info, 1.0f);
    }
}
Letters::~Letters() = default;

namespace
{
constexpr uint32_t kFlat = 0x266d, kArrow = 0x2192;
uint32_t nextCode (const std::string& s, size_t& i)
{
    const auto c = (unsigned char) s[i++];
    if (c < 0x80) return c;
    const int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
    uint32_t v = c & (0x3f >> more);
    for (int k = 0; k < more && i < s.size(); ++k) v = (v << 6) | ((unsigned char) s[i++] & 0x3f);
    return v;
}
}
double Letters::width (const std::string& t, double size, Weight w) const
{
    const auto& f = *font[w];  double x = 0;  uint32_t last = 0;
    for (size_t i = 0; i < t.size();)
    {
        const auto c = nextCode (t, i);
        if (c == kFlat) { x += 0.43; last = 0; continue; }
        if (c == kArrow) { x += 0.92; last = 0; continue; }
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics (&f.info, (int) c, &adv, &lsb);
        x += adv * f.em;
        if (last) x += stbtt_GetCodepointKernAdvance (&f.info, (int) last, (int) c) * f.em;
        last = c;
    }
    return x * size;
}
CGraphicsPath* Letters::glyph (CDrawContext& ctx, int weight, uint32_t code)
{
    auto& slot = cache[((uint64_t) weight << 32) | code];
    if (slot) return slot;
    slot = owned (ctx.createGraphicsPath());
    auto& p = *slot;
    if (code == kFlat)
    {   // bemol dibujado a mano: la fuente no lo trae
        p.beginSubpath (0.045, -0.88); p.addLine (0.045, 0.03);
        p.addBezierCurve (0.21, -0.09, 0.40, -0.21, 0.40, -0.385); p.addBezierCurve (0.40, -0.53, 0.25, -0.57, 0.11, -0.46); p.addLine (0.11, -0.88); p.closeSubpath();
        p.beginSubpath (0.11, -0.385); p.addBezierCurve (0.20, -0.49, 0.315, -0.50, 0.315, -0.385); p.addBezierCurve (0.315, -0.27, 0.22, -0.18, 0.11, -0.095); p.closeSubpath();       // hueco: sentido contrario
        return slot;
    }
    if (code == kArrow)
    {
        p.beginSubpath (0.08, -0.375); p.addLine (0.72, -0.375); p.addLine (0.56, -0.53); p.addLine (0.61, -0.58); p.addLine (0.85, -0.345); p.addLine (0.61, -0.11); p.addLine (0.56, -0.16); p.addLine (0.72, -0.315); p.addLine (0.08, -0.315); p.closeSubpath();
        return slot;
    }
    const auto& f = *font[weight];
    stbtt_vertex* v = nullptr;
    const int n = stbtt_GetCodepointShape (&f.info, (int) code, &v);
    double px = 0, py = 0;  bool open = false;
    for (int i = 0; i < n; ++i)
    {
        const double x = v[i].x * f.em, y = -v[i].y * f.em;
        switch (v[i].type)
        {
            case STBTT_vmove: if (open) p.closeSubpath(); p.beginSubpath (x, y); open = true; break;
            case STBTT_vline: p.addLine (x, y); break;
            case STBTT_vcurve: { const double cx = v[i].cx * f.em, cy = -v[i].cy * f.em; p.addBezierCurve (px + (cx - px) * 2 / 3, py + (cy - py) * 2 / 3, x + (cx - x) * 2 / 3, y + (cy - y) * 2 / 3, x, y); break; }
            case STBTT_vcubic: p.addBezierCurve (v[i].cx * f.em, -v[i].cy * f.em, v[i].cx1 * f.em, -v[i].cy1 * f.em, x, y); break;
            default: break;
        }
        px = x;  py = y;
    }
    if (open) p.closeSubpath();
    stbtt_FreeShape (&f.info, v);
    return slot;
}
double Letters::draw (CDrawContext& ctx, const std::string& t, double x, double y, double size, Weight w, CColor colour, Align align, double glow, CColor halo)
{
    const double total = width (t, size, w);
    if (align == centre) x -= total * 0.5; else if (align == right) x -= total;
    const auto& f = *font[w];
    const double base = y + f.cap * size * 0.5;
    for (int pass = glow > 0 ? 0 : 1; pass < 2; ++pass)
    {
        double at = x;  uint32_t last = 0;
        for (size_t i = 0; i < t.size();)
        {
            const auto c = nextCode (t, i);
            int adv = 0, lsb = 0;  double step = 0;
            if (c == kFlat) step = 0.43; else if (c == kArrow) step = 0.92;
            else
            {
                stbtt_GetCodepointHMetrics (&f.info, (int) c, &adv, &lsb);  step = adv * f.em;
                if (last) at += stbtt_GetCodepointKernAdvance (&f.info, (int) last, (int) c) * f.em * size;
            }
            last = c == kFlat || c == kArrow ? 0 : c;
            if (c != ' ')
            {
                auto* p = glyph (ctx, w, c);
                CGraphicsTransform tr;  tr.scale (size, size).translate (at, base);
                CDrawContext::Transform placed (ctx, tr);                     // también escala el grosor del halo, igual en todos los sistemas
                if (pass == 0)
                {
                    for (int k = 6; k >= 1; --k) { auto h = halo; h.alpha = (uint8_t) (halo.alpha * 0.055); ctx.setFrameColor (h); ctx.setLineWidth (glow * k * 0.42 / size); ctx.drawGraphicsPath (p, CDrawContext::kPathStroked); }
                }
                else { ctx.setFillColor (colour); ctx.drawGraphicsPath (p, CDrawContext::kPathFilled); }
            }
            at += step * size;
        }
    }
    return total;
}
} // namespace vox
