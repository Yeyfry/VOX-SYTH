#include <cairo/cairo-xcb.h>
#include <xcb/xcb.h>
static void releaseCairoDevice (xcb_connection_t* c)
{
    if (c == nullptr || xcb_connection_has_error (c)) return;
    auto* screen = xcb_setup_roots_iterator (xcb_get_setup (c)).data;
    if (screen == nullptr) return;
    for (auto d = xcb_screen_allowed_depths_iterator (screen); d.rem; xcb_depth_next (&d))
        for (auto v = xcb_depth_visuals_iterator (d.data); v.rem; xcb_visualtype_next (&v))
            if (v.data->visual_id == screen->root_visual)
            {
                auto* s = cairo_xcb_surface_create (c, screen->root, v.data, 1, 1);
                if (auto* device = cairo_surface_get_device (s)) cairo_device_finish (device);
                cairo_surface_destroy (s);
                return;
            }
}
