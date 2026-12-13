/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_wayland_surface.h — Wayland window glue for the Linux GUI smoke tests.
 *
 * The windowed smokes used to open an X11 display and present through an Xlib
 * surface. On a Wayland desktop that path goes through XWayland, which is not
 * part of what the gate is meant to prove and is fragile on real sessions, so
 * the tests are Wayland clients instead: one wl_display connection, one xdg
 * toplevel, and a VkSurfaceKHR from vkCreateWaylandSurfaceKHR.
 *
 * The xdg-shell protocol is not vendored; the Makefile generates the client
 * header and code from the system protocol XML with wayland-scanner at build
 * time and skips the windowed targets when that tooling is absent.
 *
 * Define VK_USE_PLATFORM_WAYLAND_KHR before including this header (the tests
 * do, next to their other Vulkan platform defines), then include it after
 * sf_vulkan_gui.h so the vulkan types are already in scope.
 *
 * Sizes: an xdg toplevel's size is the compositor's to decide, so
 * sf_wl_create() takes width and height but cannot enforce them. That is fine
 * for these tests: the GUI framework clamps its requested swapchain extent to
 * the surface capabilities whenever the surface reports a fixed extent of
 * zero (every Wayland toplevel does), so the requested size drives the
 * swapchain regardless of the window's on-screen size.
 *
 * Compiled as both C and C++: plain declarations, designated initialisers and
 * no templates, so the C smoke test and the C++ smokes share it.
 */
#ifndef SF_WAYLAND_SURFACE_H
#define SF_WAYLAND_SURFACE_H

#ifndef VK_USE_PLATFORM_WAYLAND_KHR
#error "define VK_USE_PLATFORM_WAYLAND_KHR before including sf_wayland_surface.h"
#endif

#include <poll.h>
#include <stdint.h>
#include <string.h>

#include <wayland-client.h>

#include "xdg-shell-client-protocol.h"

/* The window handle handed to the surface-creation callback. */
struct sf_wl_window {
    struct wl_display    *display;
    struct wl_compositor *compositor;
    struct xdg_wm_base   *wm_base;
    struct wl_surface    *surface;
    struct xdg_surface   *xdg_surface;
    int                   configured;
    uint32_t              configure_serial;
};

/* The compositor pings the client; ignore nothing, answer everything. */
static void sf_wl_ping(void *data, struct xdg_wm_base *base, uint32_t serial)
{
    (void)data;
    xdg_wm_base_pong(base, serial);
}

static const struct xdg_wm_base_listener sf_wl_wm_listener = {
    sf_wl_ping,
};

static void sf_wl_xdg_configure(void *data, struct xdg_surface *s, uint32_t serial)
{
    struct sf_wl_window *w = (struct sf_wl_window *)data;
    (void)s;
    w->configured = 1;
    w->configure_serial = serial;
}

static const struct xdg_surface_listener sf_wl_xdg_listener = {
    sf_wl_xdg_configure,
};

static void sf_wl_registry_global(void *data, struct wl_registry *reg,
                                  uint32_t name, const char *iface, uint32_t version)
{
    struct sf_wl_window *w = (struct sf_wl_window *)data;
    (void)version;
    if (strcmp(iface, wl_compositor_interface.name) == 0)
        w->compositor = (struct wl_compositor *)wl_registry_bind(reg, name,
                                                                 &wl_compositor_interface, 4);
    else if (strcmp(iface, xdg_wm_base_interface.name) == 0)
        w->wm_base = (struct xdg_wm_base *)wl_registry_bind(reg, name,
                                                            &xdg_wm_base_interface, 1);
}

static void sf_wl_registry_global_remove(void *data, struct wl_registry *reg, uint32_t name)
{
    (void)data;
    (void)reg;
    (void)name;
}

static const struct wl_registry_listener sf_wl_registry_listener = {
    sf_wl_registry_global,
    sf_wl_registry_global_remove,
};

/* Pump the event loop until the toplevel reports its first configure, for at
 * most timeout_ms. Returns 1 on configure, 0 on timeout or a dead connection. */
static int sf_wl_wait_configured(struct sf_wl_window *w, int timeout_ms)
{
    const int fd = wl_display_get_fd(w->display);
    for (int elapsed = 0; elapsed < timeout_ms; elapsed += 25) {
        wl_display_dispatch_pending(w->display);
        if (w->configured)
            return 1;
        wl_display_flush(w->display);
        struct pollfd pfd = { fd, POLLIN, 0 };
        const int rc = poll(&pfd, 1, 25);
        if (rc < 0)
            return 0;
        if (rc > 0) {
            /* Dispatch reads the events off the fd; a -1 is a dead connection. */
            if (wl_display_dispatch(w->display) < 0)
                return 0;
            if (w->configured)
                return 1;
        }
    }
    return 0;
}

/* Connect to the session compositor and bind the globals. Returns 1 on
 * success; on 0 the window struct is untouched and the caller SKIPs. */
static int sf_wl_open(struct sf_wl_window *w)
{
    memset(w, 0, sizeof *w);
    w->display = wl_display_connect(NULL);
    if (!w->display)
        return 0;
    struct wl_registry *reg = wl_display_get_registry(w->display);
    wl_registry_add_listener(reg, &sf_wl_registry_listener, w);
    wl_display_roundtrip(w->display);
    wl_registry_destroy(reg);
    if (!w->compositor || !w->wm_base) {
        wl_display_disconnect(w->display);
        w->display = NULL;
        return 0;
    }
    xdg_wm_base_add_listener(w->wm_base, &sf_wl_wm_listener, NULL);
    return 1;
}

/* Create the toplevel and wait for its first configure. width and height are
 * the sizes the caller wants the swapchain to use (see the header comment);
 * the window's on-screen size is the compositor's choice. Returns 1 on
 * success, 0 with everything destroyed on failure. */
static int sf_wl_create(struct sf_wl_window *w, int width, int height)
{
    (void)width;
    (void)height;
    w->surface = wl_compositor_create_surface(w->compositor);
    if (!w->surface)
        return 0;
    w->xdg_surface = xdg_wm_base_get_xdg_surface(w->wm_base, w->surface);
    if (!w->xdg_surface) {
        wl_surface_destroy(w->surface);
        w->surface = NULL;
        return 0;
    }
    struct xdg_toplevel *top = xdg_surface_get_toplevel(w->xdg_surface);
    if (!top) {
        xdg_surface_destroy(w->xdg_surface);
        wl_surface_destroy(w->surface);
        w->xdg_surface = NULL;
        w->surface = NULL;
        return 0;
    }
    xdg_surface_add_listener(w->xdg_surface, &sf_wl_xdg_listener, w);
    wl_surface_commit(w->surface);
    if (!sf_wl_wait_configured(w, 5000)) {
        xdg_toplevel_destroy(top);
        xdg_surface_destroy(w->xdg_surface);
        wl_surface_destroy(w->surface);
        w->xdg_surface = NULL;
        w->surface = NULL;
        return 0;
    }
    xdg_surface_ack_configure(w->xdg_surface, w->configure_serial);
    wl_surface_commit(w->surface);
    wl_display_dispatch_pending(w->display);
    return 1;
}

/* Tear the window down and drop the connection. Safe on a zeroed struct. */
static void sf_wl_close(struct sf_wl_window *w)
{
    if (!w || !w->display)
        return;
    if (w->xdg_surface)
        xdg_surface_destroy(w->xdg_surface);
    if (w->surface)
        wl_surface_destroy(w->surface);
    wl_display_disconnect(w->display);
    memset(w, 0, sizeof *w);
}

/* Resolve vkCreateWaylandSurfaceKHR through the instance and create the
 * surface on w->surface. This mirrors what the Windows glue does with
 * vkCreateWin32SurfaceKHR. */
static VkResult sf_wl_create_surface_cb(VkInstance instance,
                                        void *platform_data,
                                        VkSurfaceKHR *out_surface)
{
    struct sf_wl_window *w = (struct sf_wl_window *)platform_data;

    PFN_vkCreateWaylandSurfaceKHR pfn = (PFN_vkCreateWaylandSurfaceKHR)
        vkGetInstanceProcAddr(instance, "vkCreateWaylandSurfaceKHR");
    if (!pfn)
        return VK_ERROR_EXTENSION_NOT_PRESENT;

    VkWaylandSurfaceCreateInfoKHR info;
    memset(&info, 0, sizeof info);
    info.sType   = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
    info.display = w->display;
    info.surface = w->surface;

    return pfn(instance, &info, NULL, out_surface);
}

#endif /* SF_WAYLAND_SURFACE_H */