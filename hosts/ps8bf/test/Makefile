# Makefile — Linux Vulkan smoke tests for the ps8bf filter.
#
# The CPU render path is retired, so the byte-parity harness and the refrender
# comparison are gone; what remains are the Vulkan smoke tests that exercise the
# GPU framework end to end against a real ICD. run.sh builds and runs them (each
# skips when no Vulkan runtime or device is present, so the gate stays green on
# Vulkan-less machines).
#
#   make            build the four Vulkan smoke tests
#   make clean
#
# Paths are relative to this directory (hosts/ps8bf/test).

CURDIR  := $(shell pwd)
REPO    := $(CURDIR)/../../..
CORE    := $(REPO)/spektra-core
PSRC    := $(CURDIR)/../src
IMGUI   := $(CURDIR)/../third_party/imgui

CC      ?= cc
CFLAGS  ?= -std=gnu11 -O2 -g -Wall -Wextra
CXX     ?= c++
CXXFLAGS ?= -std=gnu++17 -O2 -g -Wall -Wextra

# Vulkan GPU framework (Phase 1). The smoke test is self-contained: it loads
# the Vulkan loader at runtime and needs no data pack.
GPU     := $(CORE)/gpu
VK_INCS := -I$(CORE)/third_party/vulkan-headers/include -I$(GPU)
VK_SRC  := $(GPU)/test/vk_smoke.c $(GPU)/sf_vulkan.c $(GPU)/sf_vulkan_device.c
# The windowed GUI smoke test (phase 3): the GUI framework + the loader, linked
# against X11 for the test's surface. It does not need the compute device
# framework, so it is a separate source list from VK_SRC above.
VK_GUI_SRC := $(GPU)/test/vk_gui_smoke.c $(GPU)/sf_vulkan_gui.c $(GPU)/sf_vulkan.c
# The ImGui + Vulkan GUI smoke test (phase 3): Dear ImGui core + the ImGui Vulkan
# backend + the sf_vulkan_imgui integration module + the GUI framework + the
# loader, linked against X11. The ImGui backend and the integration module are
# C++; the GUI framework and the loader are C (they use C-only initialisers), so
# the two language groups are compiled with their own compiler and linked
# together (objects in build/vki_*.o). The test drives ImGui with a fixed display
# size (no platform input backend) and presents a few frames through
# sf_vulkan_gui on an X11 surface.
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

.PHONY: all clean

all: build/vk_smoke build/vk_gui_smoke build/vk_imgui_smoke build/vk_tex_smoke

build/vk_smoke: $(VK_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(VK_INCS) -DVK_NO_PROTOTYPES $(VK_SRC) -ldl -o $@

build/vk_gui_smoke: $(VK_GUI_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) $(VK_INCS) -DVK_NO_PROTOTYPES $(VK_GUI_SRC) -lX11 -ldl -o $@

# Mixed C/C++: the C group (GUI framework + loader) and the C++ group (test +
# integration module + Dear ImGui) are compiled with their own compiler into
# build/vki_*.o, then linked. set -e stops at the first failing compile.
build/vk_imgui_smoke: $(VKI_C_SRC) $(VKI_CXX_SRC)
	@mkdir -p build
	@set -e; objs=""; \
	for src in $(VKI_C_SRC); do \
	  b="$${src##*/}"; o="build/vki_$${b%.c}.o"; \
	  $(CC) $(CFLAGS) $(VKI_INCS) -DVK_NO_PROTOTYPES -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	for src in $(VKI_CXX_SRC); do \
	  b="$${src##*/}"; o="build/vki_$${b%.cpp}.o"; \
	  $(CXX) $(CXXFLAGS) $(VKI_INCS) $(VKI_DEFS) -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	$(CXX) $$objs -lX11 -ldl -o $@

# Mixed C/C++ again: the preview-texture smoke test. Same object scheme as
# vk_imgui_smoke (objects in build/vkt_*.o), with sf_vulkan_tex.cpp added to the
# C++ group.
build/vk_tex_smoke: $(VKT_C_SRC) $(VKT_CXX_SRC)
	@mkdir -p build
	@set -e; objs=""; \
	for src in $(VKT_C_SRC); do \
	  b="$${src##*/}"; o="build/vkt_$${b%.c}.o"; \
	  $(CC) $(CFLAGS) $(VKI_INCS) -DVK_NO_PROTOTYPES -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	for src in $(VKT_CXX_SRC); do \
	  b="$${src##*/}"; o="build/vkt_$${b%.cpp}.o"; \
	  $(CXX) $(CXXFLAGS) $(VKI_INCS) $(VKI_DEFS) -c "$$src" -o "$$o"; \
	  objs="$$objs $$o"; \
	done; \
	$(CXX) $$objs -lX11 -ldl -o $@

clean:
	rm -rf build
