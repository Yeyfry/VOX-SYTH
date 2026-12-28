#pragma once
/*  El panel completo en una sola vista. Las coordenadas de todo el código son las de la imagen original (1344 x 756);
    el tamaño real de la ventana entra una sola vez, en la transformación de dibujo y en toPanel().                       */
#include "../plugin/Plugin.h"
#include "Scope.h"
#include "Skin.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/dragging.h"
#include "vstgui/lib/events.h"
#include <functional>

namespace vox
{
class Panel : public VSTGUI::CView
{
public:
    static constexpr double W = 1344, H = 756;
    struct Host { std::function<void (double)> resize; std::function<void (int, double, double)> parameterMenu; };
    Panel (Plugin&, Host);
    void tick();                                                   // ~30 veces por segundo
    void draw (VSTGUI::CDrawContext*) override;
    void drawRect (VSTGUI::CDrawContext*, const VSTGUI::CRect&) override;
    void setViewSize (const VSTGUI::CRect&, bool) override;
    void onMouseDownEvent (VSTGUI::MouseDownEvent&) override;
    void onMouseMoveEvent (VSTGUI::MouseMoveEvent&) override;
    void onMouseUpEvent (VSTGUI::MouseUpEvent&) override;
    void onMouseCancelEvent (VSTGUI::MouseCancelEvent&) override;
    void onMouseExitEvent (VSTGUI::MouseExitEvent&) override;
    void onMouseWheelEvent (VSTGUI::MouseWheelEvent&) override;
    VSTGUI::SharedPointer<VSTGUI::IDropTarget> getDropTarget() override;
    bool viewB() const { return shown[kView] > 0.5; }
    void acceptFile (const std::string& utf8Path);
    void setDropGlow (bool);

private:
    enum class Kind { none, knob, selector, voices, toggle, ab, title, analyze, chord };
    struct Zone { Kind kind = Kind::none; int id = -1; bool operator== (const Zone& o) const { return kind == o.kind && id == o.id; } };
    using Ctx = VSTGUI::CDrawContext;

    VSTGUI::CPoint toPanel (VSTGUI::CPoint) const;
    VSTGUI::CRect fromPanel (double l, double t, double r, double b) const;
    void touch (double l, double t, double r, double b) { invalidRect (fromPanel (l, t, r, b)); }
    void touchScreen() { touch (206, 166, 1138, 435); }
    Zone zoneAt (VSTGUI::CPoint) const;
    std::string help (Zone) const;
    void ensureSkin (double pixels);

    void drawControls (Ctx&);
    void drawScreen (Ctx&);
    void drawHeaderA (Ctx&);   void drawHeaderB (Ctx&);
    void drawGraph (Ctx&);     void drawRoll (Ctx&);
    void drawStatus (Ctx&);    void drawKeyboard (Ctx&);
    void drawMeter (Ctx&, double x, float level, float hold);
    void pointer (Ctx&, double cx, double cy, double degrees, double r0, double r1, double w, VSTGUI::CColor, bool glow);
    void lamp (Ctx&, double x, double y, double r, bool on);

    int page() const;
    void dragTo (double amount);
    void set (int id, double normal);
    void say (const std::string&, int ticks);
    void chooseChord (int index);
    void analyzeMenu();   void titleMenu();   void chordMenu (int index);
    void later (std::function<void()>);
    void popup (VSTGUI::SharedPointer<VSTGUI::COptionMenu>, double x, double y);
    void openFile();

    Plugin& plugin;  Host host;
    std::shared_ptr<const Skin> skin;
    Letters letters;
    VSTGUI::SharedPointer<VSTGUI::CBitmap> background[2], selector[2][3];  VSTGUI::CRect selectorAt[2];
    double pixelScale = 0;  VSTGUI::CPoint builtFor;
    Scope scope;
    Plugin::Harmony harmony;
    std::array<double, kParamCount> shown {};
    int segment = 0;  float phase = 0;  uint64_t lo = 0, hi = 0;
    AnalysisJob::State state = AnalysisJob::State::idle;  int percent = 0, failTicks = 0;
    std::array<float, 2> level { 0, 0 }, hold { 0, 0 };  std::array<int, 2> lit { -1, -1 }, holdTicks { 0, 0 };
    Zone hot, held;
    VSTGUI::CPoint last;  double grabbed = 0, travelled = 0;  bool editing = false, dropGlow = false, midi = false;
    std::string message;  int messageTicks = 0;
};
} // namespace vox
