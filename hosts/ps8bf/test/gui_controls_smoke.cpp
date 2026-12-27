/* SPDX-License-Identifier: GPL-3.0-or-later */
/* gui_controls_smoke.cpp - headless ImGui control interaction regression test.
 *
 * No Vulkan device, window system or platform input backend is needed. The
 * test drives ImGui's input events and builds the same shared helpers used by
 * the Windows dialog. */
#include "imgui.h"
#include "imgui_internal.h"
#include "sf_gui_controls.h"

#include <cmath>
#include <cstdio>

enum control_kind {
  CONTROL_FLOAT_SLIDER,
  CONTROL_INT_SLIDER,
  CONTROL_CHECKBOX,
  CONTROL_FLOAT_INPUT,
  CONTROL_INT_INPUT
};

struct fixture {
  control_kind kind;
  bool disabled;
  float f;
  int i;
  bool check;
  float input_f;
  int input_i;
  int wheel_notch;
  int changed;
  bool active;
  ImVec2 item_min;
  ImVec2 item_max;
  ImGuiID item_id;
  ImGuiID wheel_owner;

  fixture(control_kind k, bool is_disabled = false)
      : kind(k), disabled(is_disabled), f(50.0f), i(50), check(true),
        input_f(1.25f), input_i(5), wheel_notch(0), changed(0), active(false),
        item_min(0.0f, 0.0f), item_max(0.0f, 0.0f), item_id(0),
        wheel_owner(ImGuiKeyOwner_NoOwner) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL;
    io.DisplaySize = ImVec2(400.0f, 240.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
  }

  ~fixture() { ImGui::DestroyContext(); }

  void frame() {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(400.0f, 240.0f));
    ImGui::Begin("controls", NULL,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::BeginDisabled(disabled);
    ImGui::SetNextItemWidth(200.0f);
    switch(kind) {
    case CONTROL_FLOAT_SLIDER:
      ImGui::SliderFloat("##slider", &f, 0.0f, 100.0f);
      item_min = ImGui::GetItemRectMin();
      item_max = ImGui::GetItemRectMax();
      item_id = ImGui::GetItemID();
      if(sf_slider_wheel_f(&f, 0.0f, 100.0f, &wheel_notch)) changed = 1;
      wheel_owner = ImGui::GetKeyOwner(ImGuiKey_MouseWheelY);
      if(sf_reset_clicked()) {
        f = 0.0f;
        changed = 1;
      }
      break;
    case CONTROL_INT_SLIDER:
      ImGui::SliderInt("##slider", &i, 0, 100);
      item_min = ImGui::GetItemRectMin();
      item_max = ImGui::GetItemRectMax();
      item_id = ImGui::GetItemID();
      if(sf_slider_wheel_i(&i, 0, 100, &wheel_notch)) changed = 1;
      wheel_owner = ImGui::GetKeyOwner(ImGuiKey_MouseWheelY);
      if(sf_reset_clicked()) {
        i = 0;
        changed = 1;
      }
      break;
    case CONTROL_CHECKBOX: {
      bool b = check;
      const int ch = ImGui::Checkbox("##check", &b) ? 1 : 0;
      if(ch && !sf_item_disabled()) check = b ? 1 : 0;
      item_min = ImGui::GetItemRectMin();
      item_max = ImGui::GetItemRectMax();
      active = ImGui::IsItemActive();
      break;
    }
    case CONTROL_FLOAT_INPUT:
      sf_numf("##number", &input_f, "%.2f", 0.0f, 10.0f);
      item_min = ImGui::GetItemRectMin();
      item_max = ImGui::GetItemRectMax();
      active = ImGui::IsItemActive();
      break;
    case CONTROL_INT_INPUT: {
      int n = input_i;
      ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputText, false);
      const int ch = ImGui::InputInt("##number", &n, 0, 0) ? 1 : 0;
      ImGui::PopItemFlag();
      if(ch && !sf_item_disabled()) input_i = n;
      item_min = ImGui::GetItemRectMin();
      item_max = ImGui::GetItemRectMax();
      active = ImGui::IsItemActive();
      break;
    }
    }
    ImGui::EndDisabled();
    ImGui::End();
    ImGui::Render();
  }

  void hover() {
    frame();
    ImGuiIO &io = ImGui::GetIO();
    io.AddMousePosEvent((item_min.x + item_max.x) * 0.5f,
                        (item_min.y + item_max.y) * 0.5f);
    frame();
  }

  void wheel(float amount) {
    ImGui::GetIO().AddMouseWheelEvent(0.0f, amount);
    frame();
  }

  void click(int button) {
    button_event(button, true);
    button_event(button, false);
  }

  void button_event(int button, bool down) {
    ImGui::GetIO().AddMouseButtonEvent(button, down);
    frame();
  }

  void character(unsigned int c) {
    ImGui::GetIO().AddInputCharacter(c);
    frame();
  }

  void enter() {
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
    frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false);
    frame();
  }
};

static int failures = 0;

static void expect(bool condition, const char *message) {
  if(!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    ++failures;
  }
}

static bool near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

static void test_float_wheel() {
  {
    fixture f(CONTROL_FLOAT_SLIDER);
    f.hover();
    f.wheel(1.0f);
    expect(near(f.f, 51.0f), "enabled float slider accepts a wheel notch");
    expect(f.wheel_notch == 1, "enabled float wheel notch is reported");
    expect(f.changed == 1, "enabled float wheel marks the value changed");
    expect(f.wheel_owner == f.item_id, "enabled float slider owns the wheel");
  }
  {
    fixture f(CONTROL_FLOAT_SLIDER, true);
    f.hover();
    f.wheel(1.0f);
    expect(near(f.f, 50.0f), "disabled float slider ignores a wheel notch");
    expect(f.wheel_notch == 0, "disabled float wheel notch is not reported");
    expect(f.changed == 0, "disabled float wheel does not mark a change");
    expect(f.wheel_owner != f.item_id,
           "disabled float slider does not own the wheel");
  }
}

static void test_int_wheel() {
  {
    fixture f(CONTROL_INT_SLIDER);
    f.hover();
    f.wheel(1.0f);
    expect(f.i == 51, "enabled integer slider accepts a wheel notch");
    expect(f.wheel_notch == 1, "enabled integer wheel notch is reported");
    expect(f.changed == 1, "enabled integer wheel marks the value changed");
    expect(f.wheel_owner == f.item_id, "enabled integer slider owns the wheel");
  }
  {
    fixture f(CONTROL_INT_SLIDER, true);
    f.hover();
    f.wheel(1.0f);
    expect(f.i == 50, "disabled integer slider ignores a wheel notch");
    expect(f.wheel_notch == 0, "disabled integer wheel notch is not reported");
    expect(f.changed == 0, "disabled integer wheel does not mark a change");
    expect(f.wheel_owner != f.item_id,
           "disabled integer slider does not own the wheel");
  }
}

static void test_reset(control_kind kind, int button, bool disabled) {
  fixture f(kind, disabled);
  f.hover();
  f.click(button);
  if(kind == CONTROL_FLOAT_SLIDER)
    expect(near(f.f, disabled ? 50.0f : 0.0f),
           disabled ? "disabled float slider ignores reset" :
                      "enabled float slider resets");
  else
    expect(f.i == (disabled ? 50 : 0),
           disabled ? "disabled integer slider ignores reset" :
                      "enabled integer slider resets");
  expect(f.changed == (disabled ? 0 : 1),
         disabled ? "disabled reset does not mark a change" :
                    "enabled reset marks a change");
}

static void test_checkbox() {
  {
    fixture f(CONTROL_CHECKBOX);
    f.hover();
    f.click(ImGuiMouseButton_Left);
    expect(!f.check, "enabled checkbox still toggles on left click");
  }
  {
    fixture f(CONTROL_CHECKBOX, true);
    f.hover();
    f.click(ImGuiMouseButton_Left);
    expect(f.check, "disabled checkbox ignores left click");
    f.wheel(1.0f);
    f.click(ImGuiMouseButton_Middle);
    f.click(ImGuiMouseButton_Right);
    expect(f.check, "disabled checkbox ignores wheel and reset clicks");
  }
  {
    fixture f(CONTROL_CHECKBOX);
    f.hover();
    f.wheel(1.0f);
    f.click(ImGuiMouseButton_Middle);
    f.click(ImGuiMouseButton_Right);
    expect(f.check, "checkbox has no wheel or reset adjustment");
  }
}

static void test_float_input(bool disabled) {
  fixture f(CONTROL_FLOAT_INPUT, disabled);
  f.hover();
  f.button_event(ImGuiMouseButton_Left, true);
  expect(f.active == !disabled,
         disabled ? "disabled float input does not activate" :
                    "enabled float input activates");
  f.button_event(ImGuiMouseButton_Left, false);
  f.character('2');
  f.enter();
  expect(near(f.input_f, disabled ? 1.25f : 2.0f),
         disabled ? "disabled float input cannot commit text" :
                    "enabled float input commits text");
}

static void test_int_input(bool disabled) {
  fixture f(CONTROL_INT_INPUT, disabled);
  f.hover();
  f.button_event(ImGuiMouseButton_Left, true);
  expect(f.active == !disabled,
         disabled ? "disabled integer input does not activate" :
                    "enabled integer input activates");
  f.button_event(ImGuiMouseButton_Left, false);
  f.character('7');
  f.enter();
  expect(f.input_i == (disabled ? 5 : 7),
         disabled ? "disabled integer input cannot commit text" :
                    "enabled integer input commits text");
}

static void test_float_input_disabled_during_edit() {
  fixture f(CONTROL_FLOAT_INPUT);
  f.hover();
  f.button_event(ImGuiMouseButton_Left, true);
  f.button_event(ImGuiMouseButton_Left, false);
  f.character('2');
  f.disabled = true;
  f.enter();
  expect(near(f.input_f, 1.25f),
         "float input cannot commit after its row becomes disabled");
}

static void test_int_input_disabled_during_edit() {
  fixture f(CONTROL_INT_INPUT);
  f.hover();
  f.button_event(ImGuiMouseButton_Left, true);
  f.button_event(ImGuiMouseButton_Left, false);
  f.character('7');
  f.disabled = true;
  f.enter();
  expect(f.input_i == 5,
         "integer input cannot commit after its row becomes disabled");
}

int main() {
  test_float_wheel();
  test_int_wheel();
  test_reset(CONTROL_FLOAT_SLIDER, ImGuiMouseButton_Middle, false);
  test_reset(CONTROL_FLOAT_SLIDER, ImGuiMouseButton_Middle, true);
  test_reset(CONTROL_FLOAT_SLIDER, ImGuiMouseButton_Right, false);
  test_reset(CONTROL_FLOAT_SLIDER, ImGuiMouseButton_Right, true);
  test_reset(CONTROL_INT_SLIDER, ImGuiMouseButton_Middle, false);
  test_reset(CONTROL_INT_SLIDER, ImGuiMouseButton_Middle, true);
  test_reset(CONTROL_INT_SLIDER, ImGuiMouseButton_Right, false);
  test_reset(CONTROL_INT_SLIDER, ImGuiMouseButton_Right, true);
  test_checkbox();
  test_float_input(false);
  test_float_input(true);
  test_int_input(false);
  test_int_input(true);
  test_float_input_disabled_during_edit();
  test_int_input_disabled_during_edit();
  if(failures != 0) {
    std::fprintf(stderr, "%d GUI control checks failed\n", failures);
    return 1;
  }
  std::puts("OK: enabled and disabled ImGui control interactions");
  return 0;
}
