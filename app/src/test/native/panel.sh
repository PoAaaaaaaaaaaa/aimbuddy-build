#!/bin/sh
# Draws every overlay page headlessly with ImGui's error recovery enabled, which is the same check
# that aborts the app on a phone: ImGui compares the style stack at Begin() and End() and aborts when
# a PushStyleColor()/PushStyleVar() has no matching pop. Run this after touching origin_menu.cpp or
# menu_widgets.cpp; a leak aborts here instead of on the device.
#
# Usage: app/src/test/native/panel.sh
# Set CXX to pick a compiler. The binary goes to a mounted project directory, never /tmp, because
# /sdcard is mounted noexec on Android.
set -e
here=$(cd "$(dirname "$0")" && pwd)
cpp="$here/../../main/cpp"
out="${AIMBUDDY_TEST_OUT:-$here/../../../../build/native-tests}"
mkdir -p "$out"
"${CXX:-c++}" -std=c++17 -O1 -g -Wall -Wextra -Werror \
  -I"$cpp" -I"$cpp/imgui" \
  -DIMGUI_DISABLE_DEMO_WINDOWS -DIMGUI_DISABLE_DEBUG_TOOLS \
  "$here/panel_draw_check.cpp" \
  "$cpp/imgui/imgui.cpp" "$cpp/imgui/imgui_draw.cpp" "$cpp/imgui/imgui_tables.cpp" "$cpp/imgui/imgui_widgets.cpp" \
  "$cpp/renderer/origin_menu.cpp" "$cpp/renderer/menu_widgets.cpp" \
  "$cpp/settings/settings_store.cpp" \
  -o "$out/panel_draw_check"
# /sdcard is noexec, so a binary written there cannot be started directly; copy it somewhere runnable.
if [ -x "$out/panel_draw_check" ] && "$out/panel_draw_check"; then
  exit 0
fi
run="${TMPDIR:-/tmp}/panel_draw_check.$$"
cp "$out/panel_draw_check" "$run"
chmod +x "$run"
"$run"
rm -f "$run"
