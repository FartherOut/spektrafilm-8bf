/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_tex_smoke.cpp — Vulkan preview-texture smoke test (Phase 3 of the GPU plan).
 *
 * Exercises the preview-texture upload path (hosts/ps8bf/src/sf_vulkan_tex.cpp)
 * end-to-end on a real ICD and a real Wayland surface. This is the path the parameter
 * dialog's Vulkan preview uses and the one that failed in the 2026-12-08 in-host
 * validation ("preview texture upload failed"); it had never been runtime-tested,
 * because the Windows dialog wiring is not reachable from Linux.
 *
 * The test mirrors the dialog's usage: build the GUI framework, initialise Dear
 * ImGui and the ImGui Vulkan backend (the texture registers its descriptor set
 * through ImGui_ImplVulkan_AddTexture, so the backend must be up first), then
 *
 *   1. create a preview texture;
 *   2. upload a small RGBA image and check the upload succeeds, the error string
 *      is empty and a descriptor set (the ImGui texture id) is registered;
 *   3. draw it with ImGui::Image in a presented frame, so the whole
 *      upload -> descriptor-set -> sample path runs;
 *   4. upload a second image at a different size, which reallocates the image and
 *      frees + re-registers the descriptor set (the resize path), and present
 *      again.
 *
 * The signal is "the upload returns success and the frames present without a
 * Vulkan error"; there is no pixel read-back (the image is device-local). A
 * staging-memory, submit or descriptor-set failure all surface here.
 *
 * This is the Linux counterpart of the Windows dialog's preview upload: the same
 * sf_vulkan_tex module and the same frame ordering, with a Wayland surface in place
 * of the Win32 one.
 *
 * Exit codes:
 *   0  the path works, or no compositor / Vulkan runtime / device is present
 *      (SKIP)
 *   1  a compositor and device are present but the path failed (FAIL)
 *
 * The SKIP case keeps the Linux gate green on machines without a Wayland session or a
 * Vulkan ICD; any real failure still fails the gate.
 */
#define VK_USE_PLATFORM_WAYLAND_KHR 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "sf_vulkan_gui.h"
#include "sf_vulkan_imgui.h"
#include "sf_vulkan_tex.h"
#include "sf_wayland_surface.h"

/* Fill a w*h RGBA8 buffer with a deterministic gradient so the upload has real
 * (non-zero) bytes to move. */
static void sf_fill_rgba(unsigned char *rgba, int w, int h)
{
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned char *p = rgba + ((size_t)y * w + x) * 4;
            p[0] = (unsigned char)(x * 4);
            p[1] = (unsigned char)(y * 4);
            p[2] = (unsigned char)((x + y) * 2);
            p[3] = 255;
        }
    }
}

/* Build a UI that draws the preview texture (when one is registered) and report
 * the draw data's command-list count, or -1 if ImGui produced nothing. */
static int sf_imgui_build_frame(int frame, ImTextureID tex)
{
    ImGui::SetNextWindowSize(ImVec2(300.0f, 220.0f));
    ImGui::Begin("Vulkan Texture Smoke", NULL,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoMove);
    ImGui::Text("spektrafilm preview texture");
    ImGui::Text("frame %d", frame);
    ImGui::Separator();
    if (tex)
        ImGui::Image((ImTextureRef)tex, ImVec2(256.0f, 160.0f));
    else
        ImGui::Text("no texture");
    ImGui::End();

    ImGui::Render();
    ImDrawData *dd = ImGui::GetDrawData();
    return (dd && dd->CmdLists.Size > 0) ? dd->CmdLists.Size : -1;
}

int main(void)
{
    /* 1. display (SKIP when there is none, as the other smokes skip without a
     *    Vulkan ICD). */
    struct sf_wl_window win;
    if (!sf_wl_open(&win)) {
        printf("SKIP: no Wayland display (%s)\n",
               getenv("WAYLAND_DISPLAY") ? "wl_display_connect failed" : "WAYLAND_DISPLAY unset");
        return 0;
    }

    /* 2. a minimal toplevel, configured and acknowledged so the compositor knows
     *    about it before the surface is created. */
    const int W = 320, H = 240;
    if (!sf_wl_create(&win, W, H)) {
        printf("SKIP: could not create a Wayland toplevel\n");
        sf_wl_close(&win);
        return 0;
    }

    /* 3. the GUI framework. */
    sf_vulkan_gui *g = sf_vulkan_gui_create(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME,
                                            sf_wl_create_surface_cb, &win,
                                            W, H);
    if (!g) {
        const char *err = sf_vulkan_gui_last_error();
        sf_wl_close(&win);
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

    /* 5. the ImGui Vulkan backend through the integration module. The texture
     *    registers its descriptor set through this backend, so it must be up
     *    before sf_vulkan_tex_create. */
    if (!sf_vulkan_imgui_init(g)) {
        printf("FAIL: sf_vulkan_imgui_init: %s\n", sf_vulkan_imgui_last_error());
        ImGui::DestroyContext();
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }
    if (sf_vulkan_imgui_last_error()[0] != '\0') {
        printf("FAIL: ImGui backend reported a Vulkan error during init: %s\n",
               sf_vulkan_imgui_last_error());
        sf_vulkan_imgui_shutdown();
        ImGui::DestroyContext();
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }

    /* 6. the preview texture. */
    sf_vulkan_tex *tex = sf_vulkan_tex_create(g);
    if (!tex) {
        printf("FAIL: sf_vulkan_tex_create: %s\n", sf_vulkan_tex_last_error());
        sf_vulkan_imgui_shutdown();
        ImGui::DestroyContext();
        sf_vulkan_gui_destroy(g);
        sf_wl_close(&win);
        return 1;
    }

    int rc = 0;
    const int TW = 64, TH = 48; /* first upload size */
    const int RW = 32, RH = 24; /* resize upload size */
    unsigned char *rgba = (unsigned char *)malloc((size_t)TW * TH * 4);
    if (!rgba) {
        printf("FAIL: out of host memory\n");
        rc = 1;
    } else {
        sf_fill_rgba(rgba, TW, TH);

        /* 7. first upload: the image is created here and the descriptor set is
         *    registered. This is the exact call the dialog makes per preview. */
        if (!sf_vulkan_tex_update(tex, TW, TH, rgba)) {
            printf("FAIL: sf_vulkan_tex_update(%dx%d): %s\n",
                   TW, TH, sf_vulkan_tex_last_error());
            rc = 1;
        } else if (sf_vulkan_tex_last_error()[0] != '\0') {
            printf("FAIL: upload reported an error anyway: %s\n",
                   sf_vulkan_tex_last_error());
            rc = 1;
        } else if (!sf_vulkan_tex_srv(tex)) {
            printf("FAIL: upload succeeded but no descriptor set is registered\n");
            rc = 1;
        } else {
            printf("OK: uploaded %dx%d RGBA, descriptor set registered\n", TW, TH);

            /* 8. present a frame that samples the texture, so the whole
             *    upload -> descriptor-set -> ImGui::Image path runs. */
            ImTextureID id = (ImTextureID)(intptr_t)sf_vulkan_tex_srv(tex);
            for (int frame = 0; frame < 2 && rc == 0; ++frame) {
                ImGui_ImplVulkan_NewFrame();
                ImGui::NewFrame();
                int cmd_lists = sf_imgui_build_frame(frame, id);
                if (cmd_lists < 0) {
                    printf("FAIL: frame %d: ImGui produced no draw data\n", frame);
                    rc = 1;
                    break;
                }
                if (!sf_vulkan_gui_begin_frame(g, 0.118f, 0.118f, 0.118f, 1.0f)) {
                    printf("FAIL: begin frame %d: %s\n", frame,
                           sf_vulkan_gui_last_error());
                    rc = 1;
                    break;
                }
                ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                                sf_vulkan_gui_command_buffer(g));
                if (!sf_vulkan_gui_end_frame(g)) {
                    printf("FAIL: end frame %d: %s\n", frame,
                           sf_vulkan_gui_last_error());
                    rc = 1;
                    break;
                }
                const char *imgui_err = sf_vulkan_imgui_last_error();
                if (imgui_err[0] != '\0') {
                    printf("FAIL: frame %d: ImGui backend Vulkan error: %s\n",
                           frame, imgui_err);
                    rc = 1;
                    break;
                }
            }

            /* 9. resize upload: a different size reallocates the image and frees
             *    + re-registers the descriptor set (the window-resize path). */
            if (rc == 0) {
                free(rgba);
                rgba = (unsigned char *)malloc((size_t)RW * RH * 4);
                if (!rgba) {
                    printf("FAIL: out of host memory\n");
                    rc = 1;
                } else {
                    sf_fill_rgba(rgba, RW, RH);
                    if (!sf_vulkan_tex_update(tex, RW, RH, rgba)) {
                        printf("FAIL: resize upload %dx%d: %s\n",
                               RW, RH, sf_vulkan_tex_last_error());
                        rc = 1;
                    } else if (!sf_vulkan_tex_srv(tex)) {
                        printf("FAIL: resize upload succeeded but no descriptor set\n");
                        rc = 1;
                    } else {
                        printf("OK: resized to %dx%d, descriptor set re-registered\n",
                               RW, RH);

                        /* Present once more with the resized texture. */
                        ImTextureID id = (ImTextureID)(intptr_t)sf_vulkan_tex_srv(tex);
                        ImGui_ImplVulkan_NewFrame();
                        ImGui::NewFrame();
                        if (sf_imgui_build_frame(2, id) < 0) {
                            printf("FAIL: resize frame: ImGui produced no draw data\n");
                            rc = 1;
                        } else if (!sf_vulkan_gui_begin_frame(g, 0.118f, 0.118f,
                                                              0.118f, 1.0f)) {
                            printf("FAIL: resize begin frame: %s\n",
                                   sf_vulkan_gui_last_error());
                            rc = 1;
                        } else {
                            ImGui_ImplVulkan_RenderDrawData(
                                ImGui::GetDrawData(),
                                sf_vulkan_gui_command_buffer(g));
                            if (!sf_vulkan_gui_end_frame(g)) {
                                printf("FAIL: resize end frame: %s\n",
                                       sf_vulkan_gui_last_error());
                                rc = 1;
                            } else {
                                const char *imgui_err =
                                    sf_vulkan_imgui_last_error();
                                if (imgui_err[0] != '\0') {
                                    printf("FAIL: resize frame: ImGui backend "
                                           "Vulkan error: %s\n", imgui_err);
                                    rc = 1;
                                }
                            }
                        }
                    }
                }
            }
        }
        free(rgba);
    }

    sf_vulkan_tex_destroy(tex);
    sf_vulkan_imgui_shutdown();
    ImGui::DestroyContext();
    sf_vulkan_gui_destroy(g);
    sf_wl_close(&win);

    if (rc == 0)
        printf("OK: preview texture upload path works end-to-end\n");
    return rc;
}
