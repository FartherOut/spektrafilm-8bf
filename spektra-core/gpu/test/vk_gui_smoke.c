/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_gui_smoke.c — windowed Vulkan GUI smoke test (Phase 3 of the GPU plan).
 *
 * Proves the GUI framework (sf_vulkan_gui) end to end on a real ICD and a real
 * X11 surface: open the display, create a window, build the instance + surface
 * + swapchain + render pass, then run two acquire -> render-pass -> submit ->
 * present frames. The frames clear to a known colour, so a successful present is
 * the signal; there is no read-back (the swapchain image is not host-readable).
 * The second frame waits on the first frame's fence and recycles the acquire
 * semaphore, exercising the frame-loop synchronisation.
 *
 * The platform surface-creation entry point (vkCreateXlibSurfaceKHR) is not in
 * the shared loader (see sf_vulkan.h), so this test resolves it itself through
 * vkGetInstanceProcAddr, exactly as the Windows GUI glue will resolve
 * vkCreateWin32SurfaceKHR.
 *
 * Exit codes:
 *   0  the GUI path works, or no display / Vulkan runtime / device is present
 *      (SKIP)
 *   1  a display and device are present but the GUI path failed (FAIL)
 *
 * The SKIP case keeps the Linux gate green on machines without an X display or a
 * Vulkan ICD; any real failure still fails the gate.
 */
#define VK_USE_PLATFORM_XLIB_KHR 1
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sf_vulkan_gui.h"

/* The window handle handed to the surface-creation callback. */
typedef struct {
    Display *display;
    Window   window;
} sf_gui_window;

/* Resolve vkCreateXlibSurfaceKHR through the instance and create the surface.
 * This mirrors what the Windows glue does with vkCreateWin32SurfaceKHR. */
static VkResult sf_gui_create_xlib_surface(VkInstance instance,
                                           void *platform_data,
                                           VkSurfaceKHR *out_surface)
{
    sf_gui_window *w = (sf_gui_window *)platform_data;

    PFN_vkCreateXlibSurfaceKHR pfn = (PFN_vkCreateXlibSurfaceKHR)
        vkGetInstanceProcAddr(instance, "vkCreateXlibSurfaceKHR");
    if (!pfn)
        return VK_ERROR_EXTENSION_NOT_PRESENT;

    VkXlibSurfaceCreateInfoKHR info = {0};
    info.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
    info.dpy = w->display;
    info.window = w->window;

    return pfn(instance, &info, NULL, out_surface);
}

int main(void)
{
    /* 1. display (SKIP when there is none, as the compute smoke skips without a
     *    Vulkan ICD). */
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        printf("SKIP: no X display (%s)\n", getenv("DISPLAY") ? "XOpenDisplay failed" : "DISPLAY unset");
        return 0;
    }

    int screen = DefaultScreen(display);
    Window root = RootWindow(display, screen);

    /* 2. a minimal window. Mapped and synchronised so the X server knows about
     *    it before the surface is created. */
    Window window = XCreateSimpleWindow(display, root, 0, 0, 64, 48, 0, 0, 0);
    if (window == None) {
        printf("SKIP: could not create an X window\n");
        XCloseDisplay(display);
        return 0;
    }
    XMapWindow(display, window);
    XSync(display, False);

    sf_gui_window win = { display, window };

    /* 3. the GUI framework. */
    sf_vulkan_gui *g = sf_vulkan_gui_create(VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
                                            sf_gui_create_xlib_surface, &win,
                                            64, 48);
    if (!g) {
        const char *err = sf_vulkan_gui_last_error();
        XCloseDisplay(display);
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
    for (int frame = 0; frame < 2; ++frame) {
        if (!sf_vulkan_gui_begin_frame(g, 0.1f, 0.2f, 0.3f, 1.0f)) {
            printf("FAIL: begin frame %d: %s\n", frame, sf_vulkan_gui_last_error());
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }

        /* The ImGui backend would record its draw calls into the command buffer
         * here; the smoke test has nothing to draw, so the frame is just the
         * clear. */
        if (!sf_vulkan_gui_end_frame(g)) {
            printf("FAIL: end frame %d: %s\n", frame, sf_vulkan_gui_last_error());
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }
    }

    printf("OK: GUI framework presented two frames\n");

    sf_vulkan_gui_destroy(g);
    XCloseDisplay(display);
    return 0;
}
