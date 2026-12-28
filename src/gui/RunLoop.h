#pragma once
/*  Linux: el host presta su bucle de eventos (IRunLoop) y aquí se adapta al que espera VSTGUI. */
#include "base/source/fobject.h"
#include "pluginterfaces/gui/iplugview.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_x11.h"
#include "vstgui/lib/platform/platformfactory.h"
#include <algorithm>
#include <vector>

namespace vox
{
class HostRunLoop : public VSTGUI::IRunLoop, public VSTGUI::AtomicReferenceCounted
{
    struct Fd : Steinberg::Linux::IEventHandler, Steinberg::FObject
    {
        VSTGUI::IEventHandler* target = nullptr;
        void PLUGIN_API onFDIsSet (Steinberg::Linux::FileDescriptor) override { if (target) target->onEvent(); }
        DELEGATE_REFCOUNT (Steinberg::FObject)
        DEFINE_INTERFACES
            DEF_INTERFACE (Steinberg::Linux::IEventHandler)
        END_DEFINE_INTERFACES (Steinberg::FObject)
    };
    struct Tick : Steinberg::Linux::ITimerHandler, Steinberg::FObject
    {
        VSTGUI::ITimerHandler* target = nullptr;
        void PLUGIN_API onTimer() override { if (target) target->onTimer(); }
        DELEGATE_REFCOUNT (Steinberg::FObject)
        DEFINE_INTERFACES
            DEF_INTERFACE (Steinberg::Linux::ITimerHandler)
        END_DEFINE_INTERFACES (Steinberg::FObject)
    };
public:
    explicit HostRunLoop (Steinberg::FUnknown* f) : loop (f) {}
    ~HostRunLoop() noexcept override
    {
        for (auto& o : events) { o->target = nullptr; if (loop) loop->unregisterEventHandler (o); }
        for (auto& o : timers) { o->target = nullptr; if (loop) loop->unregisterTimer (o); }
    }
    /** VSTGUI guarda un solo bucle para todas las ventanas. Si el host no dio uno general, se presta el de la primera ventana
        abierta y se retira al cerrar la última: después, ese puntero ya no existe.                                                */
    static void acquire (Steinberg::FUnknown* plugFrame)
    {
        auto* f = VSTGUI::getPlatformFactory().asLinuxFactory();
        if (f == nullptr) return;
        if (windows()++ == 0 && f->getRunLoop() == nullptr) { f->setRunLoop (VSTGUI::makeOwned<HostRunLoop> (plugFrame)); lent() = true; }
    }
    static bool busy() { return windows() > 0; }
    static void release()
    {
        if (--windows() > 0 || ! lent()) return;
        lent() = false;
        if (auto* f = VSTGUI::getPlatformFactory().asLinuxFactory()) f->setRunLoop (nullptr);
    }
    bool registerEventHandler (int fd, VSTGUI::IEventHandler* h) override { return add (events, h, [&] (auto& o) { return loop->registerEventHandler (o, fd); }); }
    bool registerTimer (uint64_t ms, VSTGUI::ITimerHandler* h) override { return add (timers, h, [&] (auto& o) { return loop->registerTimer (o, ms); }); }
    bool unregisterEventHandler (VSTGUI::IEventHandler* h) override { return drop (events, h, [&] (auto& o) { loop->unregisterEventHandler (o); }); }
    bool unregisterTimer (VSTGUI::ITimerHandler* h) override { return drop (timers, h, [&] (auto& o) { loop->unregisterTimer (o); }); }
private:
    static int& windows() { static int n = 0; return n; }
    static bool& lent() { static bool b = false; return b; }
    template <typename List, typename H, typename F> bool add (List& list, H* h, F reg)
    {
        if (! loop) return false;
        auto o = Steinberg::owned (new typename List::value_type::element_type);
        o->target = h;
        if (reg (o) != Steinberg::kResultTrue) return false;
        list.push_back (o);
        return true;
    }
    template <typename List, typename H, typename F> bool drop (List& list, H* h, F unreg)
    {
        for (auto i = list.begin(); i != list.end(); ++i) if ((*i)->target == h) { (*i)->target = nullptr; if (loop) unreg (*i); list.erase (i); return true; }
        return false;
    }
    template <typename T> struct Ref : Steinberg::IPtr<T> { using element_type = T; using Steinberg::IPtr<T>::IPtr; Ref (const Steinberg::IPtr<T>& p) : Steinberg::IPtr<T> (p) {} };
    std::vector<Ref<Fd>> events;  std::vector<Ref<Tick>> timers;
    Steinberg::FUnknownPtr<Steinberg::Linux::IRunLoop> loop;
};
} // namespace vox
