/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_imgui_smoke.cpp — ImGui + Vulkan GUI smoke test (Phase 3 of the GPU plan).
 *
 * Proves the Dear ImGui Vulkan backend integrates with the GUI framework
 * (sf_vulkan_gui) and our dynamic loader on a real ICD and a real X11 surface:
 * open the display, create a window, build the GUI framework, initialise Dear
 * ImGui and the ImGui Vulkan backend through sf_vulkan_imgui, then run a few
 * frames of
 *
 *   ImGui_ImplVulkan_NewFrame -> ImGui::NewFrame -> build UI -> ImGui::Render
 *   -> sf_vulkan_gui_begin_frame -> ImGui_ImplVulkan_RenderDrawData
 *   -> sf_vulkan_gui_end_frame.
 *
 * The first frame uploads the font atlas through the backend's texture path, so
 * a successful present also exercises the Vulkan texture upload and the
 * descriptor-set allocation. The signal is "ImGui produced draw data and the
 * frames presented without a Vulkan error"; there is no read-back (the
 * swapchain image is not host-readable).
 *
 * This is the Linux counterpart of the Windows dialog's Vulkan path: the same
 * sf_vulkan_imgui module and the same frame ordering the parameter dialog uses,
 * with an X11 surface in place of the Win32 one and no input backend (the test
 * drives ImGui with a fixed display size).
 *
 * Exit codes:
 *   0  the path works, or no display / Vulkan runtime / device is present
 *      (SKIP)
 *   1  a display and device are present but the path failed (FAIL)
 *
 * The SKIP case keeps the Linux gate green on machines without an X display or a
 * Vulkan ICD; any real failure still fails the gate.
 */
#define VK_USE_PLATFORM_XLIB_KHR 1
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "sf_vulkan_gui.h"
#include "sf_vulkan_imgui.h"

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

    VkXlibSurfaceCreateInfoKHR info = {};
    info.sType  = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
    info.dpy    = w->display;
    info.window = w->window;

    return pfn(instance, &info, NULL, out_surface);
}

/* Build a small UI. Returns the draw data's command-list count, or -1 if ImGui
 * produced nothing. */
static float s_exposure = 0.0f;
static bool  s_couplers = true;

static int sf_imgui_build_frame(int frame)
{
    /* Give the window an explicit size. ImGui hides a brand-new window for one
     * frame while it measures its size (imgui.cpp "Hide new windows for one
     * frame until they calculate their size"); an explicit size suppresses that
     * so the smoke test has draw data from frame 0 and is deterministic. */
    ImGui::SetNextWindowSize(ImVec2(300.0f, 200.0f));
    ImGui::Begin("Vulkan GUI Smoke", NULL,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoMove);
    ImGui::Text("spektrafilm ImGui + Vulkan");
    ImGui::Text("frame %d", frame);
    ImGui::Separator();
    ImGui::SliderFloat("exposure", &s_exposure, -4.0f, 4.0f);
    ImGui::Checkbox("couplers", &s_couplers);
    ImGui::Button("render");
    ImGui::End();

    ImGui::Render();
    ImDrawData *dd = ImGui::GetDrawData();
    return (dd && dd->CmdLists.Size > 0) ? dd->CmdLists.Size : -1;
}

int main(void)
{
    /* 1. display (SKIP when there is none, as the other smokes skip without a
     *    Vulkan ICD). */
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        printf("SKIP: no X display (%s)\n",
               getenv("DISPLAY") ? "XOpenDisplay failed" : "DISPLAY unset");
        return 0;
    }

    int screen = DefaultScreen(display);
    Window root = RootWindow(display, screen);

    /* 2. a minimal window, mapped and synchronised so the X server knows about
     *    it before the surface is created. */
    const int W = 320, H = 240;
    Window window = XCreateSimpleWindow(display, root, 0, 0, W, H, 0, 0, 0);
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
                                            W, H);
    if (!g) {
        const char *err = sf_vulkan_gui_last_error();
        XCloseDisplay(display);
        if (strstr(err, "loader") || strstr(err, "physical device") ||
            strstr(err, "no Vulkan")) {
            printf("SKIP: GUI framework unavailable (%s)\n", err);
            return 0;
        }
        printf("FAIL: GUI framework: %s\n", err);
        return 1;
    }

    printf("device: %s\n", sf_vulkan_gui_device_name(g));

    /* 4. Dear ImGui. No platform backend: the test drives ImGui with a fixed
     *    display size (the Windows dialog uses ImGui_ImplWin32 for input). */
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL; /* don't drop an imgui.ini next to the test */
    io.DisplaySize = ImVec2((float)sf_vulkan_gui_extent(g).width,
                            (float)sf_vulkan_gui_extent(g).height);
    io.DeltaTime = 1.0f / 60.0f;

    /* 5. the ImGui Vulkan backend through the integration module (loads the
     *    backend's function table via our dynamic loader, then Init). */
    if (!sf_vulkan_imgui_init(g)) {
        printf("FAIL: sf_vulkan_imgui_init: %s\n", sf_vulkan_imgui_last_error());
        ImGui::DestroyContext();
        sf_vulkan_gui_destroy(g);
        XCloseDisplay(display);
        return 1;
    }
    if (sf_vulkan_imgui_last_error()[0] != '\0') {
        printf("FAIL: ImGui backend reported a Vulkan error during init: %s\n",
               sf_vulkan_imgui_last_error());
        sf_vulkan_imgui_shutdown();
        ImGui::DestroyContext();
        sf_vulkan_gui_destroy(g);
        XCloseDisplay(display);
        return 1;
    }

    /* 6. a few frames. Frame 0 uploads the font atlas through the backend's
     *    texture path; the rest exercise the steady-state loop. */
    const int FRAMES = 3;
    int last_cmd_lists = -1;
    for (int frame = 0; frame < FRAMES; ++frame) {
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();

        int cmd_lists = sf_imgui_build_frame(frame);
        if (cmd_lists < 0) {
            printf("FAIL: frame %d: ImGui produced no draw data\n", frame);
            sf_vulkan_imgui_shutdown();
            ImGui::DestroyContext();
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }
        last_cmd_lists = cmd_lists;

        if (!sf_vulkan_gui_begin_frame(g, 0.118f, 0.118f, 0.118f, 1.0f)) {
            printf("FAIL: begin frame %d: %s\n", frame, sf_vulkan_gui_last_error());
            sf_vulkan_imgui_shutdown();
            ImGui::DestroyContext();
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                        sf_vulkan_gui_command_buffer(g));
        if (!sf_vulkan_gui_end_frame(g)) {
            printf("FAIL: end frame %d: %s\n", frame, sf_vulkan_gui_last_error());
            sf_vulkan_imgui_shutdown();
            ImGui::DestroyContext();
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }

        const char *imgui_err = sf_vulkan_imgui_last_error();
        if (imgui_err[0] != '\0') {
            printf("FAIL: frame %d: ImGui backend Vulkan error: %s\n",
                   frame, imgui_err);
            sf_vulkan_imgui_shutdown();
            ImGui::DestroyContext();
            sf_vulkan_gui_destroy(g);
            XCloseDisplay(display);
            return 1;
        }
    }

    printf("OK: ImGui + Vulkan GUI presented %d frames (%d draw lists/frame)\n",
           FRAMES, last_cmd_lists);

    sf_vulkan_imgui_shutdown();
    ImGui::DestroyContext();
    sf_vulkan_gui_destroy(g);
    XCloseDisplay(display);
    return 0;
}
