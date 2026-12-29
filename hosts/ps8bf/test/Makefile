# Makefile - host-side and Vulkan smoke tests for the ps8bf filter.
#
# The CPU render path is retired, so the byte-parity harness and the refrender
# comparison are gone; what remains are the Vulkan smoke tests that exercise the
# GPU framework end to end against a real ICD. run.sh builds and runs them (each
# skips when no Vulkan runtime or device is present, so the gate stays green on
# Vulkan-less machines).
#
#   make            build the host-side and Vulkan smoke tests
#   make clean
#
# Paths are relative to this directory (hosts/ps8bf/test).

CURDIR  := $(shell pwd)
REPO    := $(CURDIR)/../../..
CORE    := $(REPO)/spektra-core
PSRC    := $(CURDIR)/../src
IMGUI   := $(CURDIR)/../third_party/imgui

PYTHON  ?= python3
LENS_DATA_DIR := $(CORE)/gpu/data/lens_profiles
LENS_DATA := $(wildcard $(LENS_DATA_DIR)/*.json)
LENS_GEN := build/gen/lens_profiles_generated.h
STOCK_GEN := build/gen/stock_lists.h build/gen/sf_ofx_stock_order.h
STOCK_DATA := $(wildcard $(CORE)/gpu/data/spektrafilm/profiles/*.json)

CC      ?= cc
CFLAGS  ?= -std=gnu11 -O2 -g -Wall -Wextra
CXX     ?= c++
CXXFLAGS ?= -std=gnu++17 -O2 -g -Wall -Wextra

# Vulkan GPU framework (Phase 1). The smoke test is self-contained: it loads
# the Vulkan loader at runtime and needs no data pack.
GPU     := $(CORE)/gpu
VK_INCS := -I$(CORE)/third_party/vulkan-headers/include -I$(GPU)
VK_SRC  := $(GPU)/test/vk_smoke.c $(GPU)/sf_vulkan.c $(GPU)/sf_vulkan_device.c
# The windowed GUI smoke test (phase 3): the GUI framework + the loader, with a
# Wayland surface for the test (see sf_wayland_surface.h below). It does not
# need the compute device framework, so it is a separate source list from
# VK_SRC above.
VK_GUI_SRC := $(GPU)/test/vk_gui_smoke.c $(GPU)/sf_vulkan_gui.c $(GPU)/sf_vulkan.c
# The ImGui + Vulkan GUI smoke test (phase 3): Dear ImGui core + the ImGui Vulkan
# backend + the sf_vulkan_imgui integration module + the GUI framework + the
# loader, with a Wayland surface. The ImGui backend and the integration module
# are C++; the GUI framework and the loader are C (they use C-only initialisers),
# so the two language groups are compiled with their own compiler and linked
# together (objects in build/vki_*.o). The test drives ImGui with a fixed display
# size (no platform input backend) and presents a few frames through
# sf_vulkan_gui on a Wayland surface.
VKI_INCS   := -I$(PSRC) -I$(GPU) \
              -I$(CORE)/third_party/vulkan-headers/include \
              -I$(IMGUI) -I$(IMGUI)/backends
VKI_DEFS   := -DVK_NO_PROTOTYPES -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS \
              -DIMGUI_DISABLE_DEMO_WINDOWS -DIMGUI_DEFINE_MATH_OPERATORS
VKI_C_SRC   := $(GPU)/sf_vulkan.c $(GPU)/sf_vulkan_gui.c
VKI_CXX_SRC := $(GPU)/test/vk_imgui_smoke.cpp $(PSRC)/sf_vulkan_imgui.cpp \
               $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp \
               $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp \
               $(IMGUI)/backends/imgui_impl_vulkan.cpp
# Headless interaction test for the shared dialog controls. It needs only the
# ImGui core and the same input-event API used by the Windows backend.
GUI_TEST_INCS := -I$(PSRC) -I$(IMGUI)
GUI_TEST_DEFS := -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS \
                 -DIMGUI_DISABLE_DEMO_WINDOWS -DIMGUI_DEFINE_MATH_OPERATORS
GUI_TEST_CXX_SRC := gui_controls_smoke.cpp $(IMGUI)/imgui.cpp \
                    $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp \
                    $(IMGUI)/imgui_widgets.cpp
# The preview-texture smoke test (phase 3): the same GUI framework + loader +
# ImGui backend as vk_imgui_smoke, plus the preview-texture module
# (hosts/ps8bf/src/sf_vulkan_tex.cpp, portable C++), driving the upload path the
# dialog's Vulkan preview uses. Same mixed C/C++ build as vk_imgui_smoke.
VKT_C_SRC   := $(VKI_C_SRC)
VKT_CXX_SRC := $(GPU)/test/vk_tex_smoke.cpp $(PSRC)/sf_vulkan_imgui.cpp \
               $(PSRC)/sf_vulkan_tex.cpp \
               $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp \
               $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp \
               $(IMGUI)/backends/imgui_impl_vulkan.cpp

# The windowed smokes are Wayland clients (xdg-shell), not X11: on a Wayland
# desktop the X11 path went through XWayland and was fragile in real sessions.
# The xdg-shell protocol is not vendored, so wayland-scanner generates the
# client header and code from the system protocol XML at build time. Without
# the client library, the scanner or a protocol XML the windowed targets are
# not built at all and run.sh skips them; vk_smoke stays headless either way.
WL_CFLAGS := $(shell pkg-config --cflags wayland-client 2>/dev/null)
WL_LIBS   := $(shell pkg-config --libs wayland-client 2>/dev/null)
XDG_XML   := $(shell for f in /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
                     /usr/share/qt6/wayland/protocols/xdg-shell/xdg-shell.xml; do \
                     [ -f "$$f" ] && echo "$$f" && break; done)
HAVE_WAYLAND := $(shell if command -v wayland-scanner >/dev/null 2>&1 && \
                        [ -n "$(WL_LIBS)" ] && [ -n "$(XDG_XML)" ]; then echo yes; fi)
WL_GEN_DIR := build/gen
WL_GEN_H   := $(WL_GEN_DIR)/xdg-shell-client-protocol.h
WL_GEN_C   := $(WL_GEN_DIR)/xdg-shell-client-protocol.c
WL_OBJ     := build/obj/xdg_shell.o

ifeq ($(HAVE_WAYLAND),yes)
WINDOWED_TARGETS := build/vk_gui_smoke build/vk_imgui_smoke build/vk_tex_smoke
else
WINDOWED_TARGETS :=
endif

.PHONY: all clean

all: build/lens_profile_smoke build/gui_controls_smoke build/gpu_params_smoke build/vk_smoke $(WINDOWED_TARGETS)

# The generated header is also the input to the small host-side lens apply test.
# It is rebuilt whenever the generator, schema contract or any lens JSON changes.
$(LENS_GEN): $(CORE)/gpu/tools/gen_lens_profiles.py \
             $(CORE)/gpu/tools/data_lens_profiles.py $(LENS_DATA)
	@mkdir -p $(dir $@)
	$(PYTHON) $(CORE)/gpu/tools/gen_lens_profiles.py $@ --data-dir $(LENS_DATA_DIR)

build/gen/stock_lists.h: $(CORE)/gpu/tools/gen_stock_lists.py \
                         $(CORE)/gpu/tools/data_stock_lists.py $(STOCK_DATA)
	@mkdir -p $(dir $@)
	$(PYTHON) $(CORE)/gpu/tools/gen_stock_lists.py $@

build/gen/sf_ofx_stock_order.h: $(CORE)/gpu/tools/gen_ofx_stock_order.py \
                                $(CORE)/gpu/tools/data_stock_lists.py $(STOCK_DATA)
	@mkdir -p $(dir $@)
	$(PYTHON) $(CORE)/gpu/tools/gen_ofx_stock_order.py $@

build/lens_profile_smoke: lens_profile_smoke.cpp $(LENS_GEN) $(PSRC)/params.h
	$(CXX) $(CXXFLAGS) -I$(PSRC) -Ibuild/gen $< -o $@

build/params_test.o: $(PSRC)/params.c $(PSRC)/params.h \
                     build/gen/stock_lists.h $(CORE)/sim_port/sp_color.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(PSRC) -I$(CORE)/sim_port -Ibuild/gen -c $< -o $@

build/sp_color_test.o: $(CORE)/sim_port/sp_color.c $(CORE)/sim_port/sp_color.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(CORE)/sim_port -c $< -o $@

build/gpu_params_smoke: gpu_params_smoke.cpp $(PSRC)/sf_gpu_params.cpp \
                        $(PSRC)/sf_gpu_params.h $(PSRC)/params.h $(STOCK_GEN) \
                        build/params_test.o build/sp_color_test.o
	$(CXX) $(CXXFLAGS) -I$(PSRC) -I$(GPU) -Ibuild/gen \
	  gpu_params_smoke.cpp $(PSRC)/sf_gpu_params.cpp \
	  build/params_test.o build/sp_color_test.o -lm -o $@

build/gui_controls_smoke: $(GUI_TEST_CXX_SRC) $(PSRC)/sf_gui_controls.h \
                          $(IMGUI)/imgui.h $(IMGUI)/imgui_internal.h
	$(CXX) $(CXXFLAGS) $(GUI_TEST_INCS) $(GUI_TEST_DEFS) $(GUI_TEST_CXX_SRC) -o $@

$(WL_GEN_H): $(XDG_XML)
	@mkdir -p $(WL_GEN_DIR)
	wayland-scanner client-header $< $@

$(WL_GEN_C): $(XDG_XML)
	@mkdir -p $(WL_GEN_DIR)
	wayland-scanner private-code $< $@

$(WL_OBJ): $(WL_GEN_C)
	@mkdir -p build/obj
	$(CC) $(CFLAGS) $(WL_CFLAGS) -I$(WL_GEN_DIR) -c $< -o $@

build/vk_smoke: $(VK_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(VK_INCS) -DVK_NO_PROTOTYPES $(VK_SRC) -ldl -o $@

build/vk_gui_smoke: $(VK_GUI_SRC) $(WL_GEN_H) $(WL_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) $(VK_INCS) -I$(WL_GEN_DIR) $(WL_CFLAGS) -DVK_NO_PROTOTYPES \
	  $(VK_GUI_SRC) $(WL_OBJ) $(WL_LIBS) -ldl -o $@

# Mixed C/C++: the C group (GUI framework + loader) and the C++ group (test +
# integration module + Dear ImGui) are compiled with their own compiler into
# build/vki_*.o, then linked. set -e stops at the first failing compile.
build/vk_imgui_smoke: $(VKI_C_SRC) $(VKI_CXX_SRC) $(WL_GEN_H) $(WL_OBJ)
	@mkdir -p build
	@set -e; objs=""; \
	for src in $(VKI_C_SRC); do \
	  b="$${src##*/}"; o="build/vki_$${b%.c}.o"; \
	  $(CC) $(CFLAGS) $(VKI_INCS) -DVK_NO_PROTOTYPES -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	for src in $(VKI_CXX_SRC); do \
	  b="$${src##*/}"; o="build/vki_$${b%.cpp}.o"; \
	  $(CXX) $(CXXFLAGS) $(VKI_INCS) -I$(WL_GEN_DIR) $(WL_CFLAGS) $(VKI_DEFS) -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	$(CXX) $$objs $(WL_OBJ) $(WL_LIBS) -ldl -o $@

# Mixed C/C++ again: the preview-texture smoke test. Same object scheme as
# vk_imgui_smoke (objects in build/vkt_*.o), with sf_vulkan_tex.cpp added to the
# C++ group.
build/vk_tex_smoke: $(VKT_C_SRC) $(VKT_CXX_SRC) $(WL_GEN_H) $(WL_OBJ)
	@mkdir -p build
	@set -e; objs=""; \
	for src in $(VKT_C_SRC); do \
	  b="$${src##*/}"; o="build/vkt_$${b%.c}.o"; \
	  $(CC) $(CFLAGS) $(VKI_INCS) -DVK_NO_PROTOTYPES -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	for src in $(VKT_CXX_SRC); do \
	  b="$${src##*/}"; o="build/vkt_$${b%.cpp}.o"; \
	  $(CXX) $(CXXFLAGS) $(VKI_INCS) -I$(WL_GEN_DIR) $(WL_CFLAGS) $(VKI_DEFS) -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	$(CXX) $$objs $(WL_OBJ) $(WL_LIBS) -ldl -o $@

clean:
	rm -rf build
