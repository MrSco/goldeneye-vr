#!/usr/bin/env bash
# Vision Pro's soft keyboard in the simulator (docs/visionos-native.md): the
# game boots into Multiplayer's Online folder (the resume marker), the test
# rig's pad takes it to Join with a Code and opens its box, which brings up the
# keyboard window; the rig types into the window's field and presses its
# Return (port/pc/pc_testinput.c on Vision Pro), and the game must join that
# code. Run on the Mac after
#
#     tools/build_visionos_native.sh simulator --app
#
#     tools/visionos_sim_keyboard_test.sh [simulator udid]
#
# Needs the app installed once with the ROM in its Documents. The lobby and
# the other services are dead local addresses: nothing reaches them. Shots
# and logs land in $OUT (default /tmp/gevr-vos-keyboard).
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SIM="${1:-$(xcrun simctl list devices | awk -F'[()]' '/Apple Vision Pro \(/ {print $2; exit}')}"
APP="$ROOT/build/visionos-simulator/app/GoldenEyeVR.app"
ID=$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$APP/Info.plist")
OUT="${OUT:-/tmp/gevr-vos-keyboard}"
rm -rf "$OUT"; mkdir -p "$OUT"

xcrun simctl boot "$SIM" 2>/dev/null
xcrun simctl terminate "$SIM" "$ID" 2>/dev/null
xcrun simctl install "$SIM" "$APP" || exit 1
DOCS=$(xcrun simctl get_app_container "$SIM" "$ID" data)/Documents
[ -n "$(ls "$DOCS"/*.z64 2>/dev/null)" ] || { echo "no ROM in $DOCS" >&2; exit 1; }
rm -f "$DOCS/gevr.log" "$DOCS/vr_debug.txt"
# a run the simulator stopped is a crash to the reports: its offer would open the launcher
sed -i "" "/debug_reports.foreground/d; /debug_reports.run_pid/d" "$DOCS/gevr_prefs.txt" 2>/dev/null
echo "online $(date +%s)" > "$DOCS/gevr_resume.txt"
cat > "$DOCS/gevr_keyboard_test.txt" <<'S'
12000 axis lefty 1 150
12600 axis lefty 1 150
13200 axis lefty 1 150
14500 pad a 100
16500 pad a 100
19000 text abcd
19400 text 2345
20500 key Return 100
30000 quit
S
for v in GEVR_FRIENDS_URL GEVR_REPORTS_URL GEVR_UPDATES_URL; do export SIMCTL_CHILD_$v=http://127.0.0.1:9; done
export SIMCTL_CHILD_GEVR_LOBBY_URL=http://127.0.0.1:9/v1/lobbies
xcrun simctl launch "$SIM" "$ID" --input-script gevr_keyboard_test.txt >/dev/null || exit 1
for t in 1 2 3 4 5 6 7; do
  sleep 5
  xcrun simctl io "$SIM" screenshot "$OUT/shot$t.png" >/dev/null 2>&1
done
xcrun simctl terminate "$SIM" "$ID" 2>/dev/null
cp "$DOCS/gevr.log" "$DOCS/vr_debug.txt" "$OUT/" 2>/dev/null
if grep -q "online: join ABCD2345" "$OUT/vr_debug.txt"; then
  echo "PASS: typed in the keyboard window, the game joined ABCD2345 (shots in $OUT)"
  exit 0
fi
echo "FAIL: no \"online: join ABCD2345\" (logs and shots in $OUT)"
grep -E "online:|input script|resume:" "$OUT/vr_debug.txt" "$OUT/gevr.log" | tail -20
exit 1
