/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_gui_smoke.c — windowed Vulkan GUI smoke test (Phase 3 of the GPU plan).
 *
 * Proves the GUI framework (sf_vulkan_gui) end to end on a real ICD and a real
 * Wayland surface: connect to the session compositor, create an xdg toplevel,
 * build the instance + surface + swapchain + render pass, then run acquire ->
 * render-pass -> submit -> present frames. The frames clear to a known colour,
 * so a successful present is the signal; there is no read-back (the swapchain
 * image is not host-readable). The second frame waits on the first frame's
 * fence and recycles the acquire semaphore, exercising the frame-loop
 * synchronisation.
 *
 * The test then recreates the swapchain at a new extent (grow, present, shrink,
 * present), which is the path the dialog takes on every resize and on
 * maximise; it is the regression cover for the freeze-on-maximise bug, where a
 * failed recreation left a NULL swapchain for the next acquire. An xdg toplevel's
 * size is the compositor's to decide, so the resize drives the framework's
 * extent directly: on Wayland the surface reports a fixed extent of zero and the
 * requested size is what the swapchain is rebuilt to.
 *
 * The platform surface-creation entry point (vkCreateWaylandSurfaceKHR) is not
 * in the shared loader (see sf_vulkan.h), so the test resolves it itself
 * through vkGetInstanceProcAddr (sf_wayland_surface.h), exactly as the Windows
 * GUI glue resolves vkCreateWin32SurfaceKHR.
 *
 * Exit codes:
 *   0  the GUI path works, or no compositor / Vulkan runtime / device is
 *      present (SKIP)
 *   1  a compositor and device are present but the GUI path failed (FAIL)
 *
 * The SKIP case keeps the Linux gate green on machines without a Wayland
 * session or a Vulkan ICD; any real failure still fails the gate.
 */
#define VK_USE_PLATFORM_WAYLAND_KHR 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sf_vulkan_gui.h"
#include "sf_wayland_surface.h"

/* Present `count` clear frames through the GUI framework. Returns 1 on success;
 * on failure prints the framework error (prefixed with `label`) and returns 0,
 * leaving cleanup to the caller. The ImGui backend would record its draw calls
 * into the command buffer between begin and end; the smoke test has nothing to
 * draw, so each frame is just the clear. */
static int sf_gui_present_frames(sf_vulkan_gui *g, int count, const char *label)
{
    for (int frame = 0; frame < count; ++frame) {
        if (!sf_vulkan_gui_begin_frame(g, 0.1f, 0.2f, 0.3f, 1.0f)) {
            printf("FAIL: %s: begin frame %d: %s\n", label, frame,
                   sf_vulkan_gui_last_error());
            return 0;
        }
        if (!sf_vulkan_gui_end_frame(g)) {
            printf("FAIL: %s: end frame %d: %s\n", label, frame,
                   sf_vulkan_gui_last_error());
            return 0;
        }
    }
    return 1;
}

int main(void)
{
    /* 1. compositor (SKIP when there is none, as the compute smoke skips without
     *    a Vulkan ICD). */
    struct sf_wl_window win;
    if (!sf_wl_open(&win)) {
        printf("SKIP: no Wayland display (%s)\n",
               getenv("WAYLAND_DISPLAY") ? "wl_display_connect failed" : "WAYLAND_DISPLAY unset");
        return 0;
    }

    /* 2. a minimal toplevel, configured and acknowledged so the compositor knows
     *    about it before the surface is created. */
    if (!sf_wl_create(&win, 64, 48)) {
        printf("SKIP: could not create a Wayland toplevel\n");
        sf_wl_close(&win);
        return 0;
    }

    /* 3. the GUI framework. */
    sf_vulkan_gui *g = sf_vulkan_gui_create(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME,
                                            sf_wl_create_surface_cb, &win,
                                            64, 48);
    if (!g) {
        const char *err = sf_vulkan_gui_last_error();
        sf_wl_close(&win);
        /* No device / no swapchain support is a SKIP; a genuine framework fault
         * on a capable machine is a FAIL. We cannot tell them apart from here,
         * so follow the compute smoke's lead and SKIP when the loader or device
         * is simply absent. */
        if (strstr(err, "loader") || strstr(err, "physical device") ||
            strstr(err, "no Vulkan")) {
            printf("SKIP: GUI framework unavailable (%s)\n", err);
            return 0;
        }
        printf("FAIL: GUI framework: %s\n", err);
        return 1;
    }

    printf("device: %s\n", sf_vulkan_gui_device_name(g));
    printf("swapchain: %ux%u, %u images, format %d\n",
           sf_vulkan_gui_extent(g).width, sf_vulkan_gui_extent(g).height,
           sf_vulkan_gui_image_count(g), (int)sf_vulkan_gui_surface_format(g));

    /* 4. two frames: acquire, begin the render pass (clear), end, submit,
     *    present. The first frame proves the acquire/render/present path; the
     *    second waits on the first frame's fence and recycles the acquire
     *    semaphore, exercising the frame-loop synchronisation. The clear colour
     *    is irrelevant to the signal; a clean return from end_frame is what
     *    proves the present path. */
    if (!sf_gui_present_frames(g, 2, "initial")) {
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }

    /* 5. resize: exercise the swapchain-recreation path that the dialog hits on
     *    every window resize and, critically, on maximise (the freeze-on-
     *    maximise regression). Recreate the swapchain at a larger extent,
     *    present again, then shrink back and present once more. A failure here
     *    means the recreation left the context without a usable swapchain. */
    if (!sf_vulkan_gui_resize(g, 256, 192)) {
        printf("FAIL: resize to 256x192: %s\n", sf_vulkan_gui_last_error());
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }
    printf("after grow: swapchain %ux%u, %u images\n",
           sf_vulkan_gui_extent(g).width, sf_vulkan_gui_extent(g).height,
           sf_vulkan_gui_image_count(g));
    if (!sf_gui_present_frames(g, 2, "after grow")) {
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }

    if (!sf_vulkan_gui_resize(g, 64, 48)) {
        printf("FAIL: resize back to 64x48: %s\n", sf_vulkan_gui_last_error());
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }
    printf("after shrink: swapchain %ux%u, %u images\n",
           sf_vulkan_gui_extent(g).width, sf_vulkan_gui_extent(g).height,
           sf_vulkan_gui_image_count(g));
    if (!sf_gui_present_frames(g, 2, "after shrink")) {
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }

    printf("OK: GUI framework presented frames across a resize\n");

    sf_vulkan_gui_destroy(g);
    sf_wl_close(&win);
    return 0;
}
