/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gui_controls.h - shared ImGui control interactions.
 *
 * The dialog and its headless interaction test use these helpers directly.
 * Dear ImGui rejects disabled widget clicks, but a disabled item still becomes
 * HoveredId. SetItemKeyOwner() therefore needs an explicit disabled check
 * before it can claim the mouse wheel; IsItemHovered() alone does not protect
 * the custom wheel path. */
#ifndef SF_GUI_CONTROLS_H
#define SF_GUI_CONTROLS_H

#include "imgui.h"

#include <stdio.h>
#include <stdlib.h>

static int sf_item_disabled(void)
{
  return (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;
}

static int sf_reset_clicked(void)
{
  return !sf_item_disabled() && ImGui::IsItemHovered() &&
         (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
          ImGui::IsMouseClicked(ImGuiMouseButton_Right));
}

/* printf() into out, then rewrite the decimal point as a comma. The value is
 * passed as a double, so fmt must be a floating-point format ("%.2f"). */
static void sf_num_txt(char *out, size_t out_size, const char *fmt, double v)
{
  char *p;
  snprintf(out, out_size, fmt, v);
  for(p = out; *p != '\0'; p++)
    if(*p == '.') *p = ',';
}

/* European number formatting: every number the GUI shows takes ',' as the
 * decimal separator, and the number fields accept one when typed.
 *
 * Dear ImGui formats slider and input values with ImFormatString() - printf(),
 * so always '.' - and reads a number field with sscanf("%f"), which only
 * understands '.'. Its locale hook, ImGuiPlatformIO::Platform_LocaleDecimalPoint
 * (set to ',' where the context is created here), only rewrites the input text
 * filter: a typed '.' or ',' becomes the configured separator, so the keyboard
 * side is covered by that one line and the rest is done by the formatting and
 * input helpers. sf_num_txt() formats a number with a comma and sf_numf() is a
 * comma-aware InputFloat; sf_slider_text() in the dialog draws slider values. */

/* InputFloat that shows and accepts a comma. The value is staged in a buffer
 * of its own, re-seeded from *v whenever anything else moved the value (the
 * slider, a preset, a reset) and written back once the edit is committed -
 * with the comma turned back into a dot for strtod().
 *
 * "Committed" is the point of the LiveEditOnInputText push below. That flag is
 * on by default, and with it on ImGui copies the text to the buffer and returns
 * non-zero on every keystroke, which would re-render the preview as fast as the
 * user types. With it off, InputText returns non-zero only when the edit is
 * finished: Enter, Tab, or losing focus to a click anywhere else. That is also
 * when it copies the edited text into the buffer, so the parse below sees a
 * whole number rather than a half-typed one. While the field is being edited
 * ImGui keeps its own copy of the text, so re-seeding the buffer here cannot
 * disturb a half-typed number. The field clamps to the row's range, as the
 * slider does. A row that becomes disabled cannot commit its staged text. */
static int sf_numf(const char *label, float *v, const char *fmt,
                   float lo, float hi)
{
  static char txt[64];
  static float txt_v = 0.0f;
  static ImGuiID txt_id = 0;
  const ImGuiInputTextFlags flags =
      (ImGuiInputTextFlags)(ImGuiInputTextFlags_CharsScientific |
                            ImGuiInputTextFlags_AutoSelectAll);
  char fix[64];
  char *end;
  ImGuiID id = ImGui::GetID(label);
  size_t i;
  float f;
  int ch;

  if(id != txt_id || *v != txt_v)
  {
    sf_num_txt(txt, sizeof txt, fmt, (double)*v);
    txt_id = id;
    txt_v = *v;
  }
  ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputText, false);
  ch = ImGui::InputText(label, txt, sizeof txt, flags) ? 1 : 0;
  ImGui::PopItemFlag();
  if(!ch) return 0;
  if(sf_item_disabled())
  {
    sf_num_txt(txt, sizeof txt, fmt, (double)*v);
    txt_id = id;
    txt_v = *v;
    return 0;
  }

  for(i = 0; i + 1 < sizeof fix && txt[i] != '\0'; i++)
    fix[i] = (txt[i] == ',') ? '.' : txt[i];
  fix[i] = '\0';
  f = (float)strtod(fix, &end);
  if(end == fix) /* nothing readable: put the stored value back on screen */
  {
    sf_num_txt(txt, sizeof txt, fmt, (double)*v);
    return 0;
  }
  if(f < lo) f = lo;
  if(f > hi) f = hi;
  ch = (f != *v);
  *v = f;
  txt_v = f;
  sf_num_txt(txt, sizeof txt, fmt, (double)f); /* show its significant digits */
  return ch;
}

/* Mouse-wheel adjustment for the slider that was just submitted. Must be called
 * with the slider as the last item. Claiming ImGuiKey_MouseWheelY (even while
 * the wheel is idle) stops the settings pane from scrolling whenever the cursor
 * hovers a slider, so the pane only scrolls when the wheel is over empty space.
 * One notch moves by 1% of the range (Shift = 0.1%). Returns non-zero when the
 * value changed, and notes that the change came from the wheel: a rolling wheel
 * is a series of notches with pauses between them, and the preview waits for
 * the series instead of rendering every notch. Disabled sliders do not claim
 * the wheel or change value, leaving the wheel available to the pane. */
static int sf_slider_wheel_f(float *v, float lo, float hi, int *wheel_notch)
{
  ImGuiIO &io = ImGui::GetIO();
  float step, nv;
  if(sf_item_disabled()) return 0;
  if(!ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY)) return 0;
  if(io.MouseWheel == 0.0f) return 0;
  step = (hi - lo) * (io.KeyShift ? 0.001f : 0.01f);
  if(step <= 0.0f) return 0;
  nv = *v + step * io.MouseWheel;
  if(nv < lo) nv = lo;
  if(nv > hi) nv = hi;
  if(nv == *v) return 0;
  *v = nv;
  if(wheel_notch) *wheel_notch = 1;
  return 1;
}

/* Integer counterpart of sf_slider_wheel_f: one notch moves by at least one
 * unit (or 1% of the range for wide ranges). */
static int sf_slider_wheel_i(int *v, int lo, int hi, int *wheel_notch)
{
  ImGuiIO &io = ImGui::GetIO();
  int step, nv, dir;
  if(sf_item_disabled()) return 0;
  if(!ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY)) return 0;
  if(io.MouseWheel == 0.0f) return 0;
  step = (hi - lo) / 100;
  if(step < 1) step = 1;
  dir = (io.MouseWheel > 0.0f) ? 1 : -1;
  nv = *v + dir * step;
  if(nv < lo) nv = lo;
  if(nv > hi) nv = hi;
  if(nv == *v) return 0;
  *v = nv;
  if(wheel_notch) *wheel_notch = 1;
  return 1;
}

#endif /* SF_GUI_CONTROLS_H */
