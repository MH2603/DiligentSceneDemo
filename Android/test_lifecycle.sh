#!/usr/bin/env bash
# Android smoke + lifecycle test. Drives the app with adb and records, per step,
# a screenshot and the app's log lines.
#
#   Android/test_lifecycle.sh <adb-serial> <gl|vk> <out-dir> [--no-rotate]
#   APP_ARGS="--scene empty" Android/test_lifecycle.sh ...   # shared app flags (intent extra "args")
#
# Steps: start -> 1-finger swipe (orbit) -> HOME (surface lost) -> relaunch
# (surface restored) -> rotate (emulator only) -> BACK (full shutdown).
# Exit code: 0 if no Diligent ERROR lines and no native crash, else 1.
set -u
SERIAL=$1; MODE=$2; OUT=$3; ROTATE=1
[ "${4:-}" = "--no-rotate" ] && ROTATE=0
PKG=com.diligentscenedemo
ACT=$PKG/android.app.NativeActivity
ADB=(adb -s "$SERIAL")
EXTRA=()
[ -n "${APP_ARGS:-}" ] && EXTRA=(--es args "'$APP_ARGS'") # quoted for the device shell
mkdir -p "$OUT"
LOG="$OUT/${MODE}_logcat.txt"

shot() { "${ADB[@]}" exec-out screencap -p > "$OUT/${MODE}_$1.png"; }
mark() { "${ADB[@]}" shell log -t TESTSTEP "$1"; }
wait_log() { # wait until a regex appears in the log (max $2 seconds)
    for _ in $(seq 1 "$2"); do grep -q -E "$1" "$LOG" && return 0; sleep 1; done
    echo "timeout waiting for: $1"; return 1
}

"${ADB[@]}" shell am force-stop $PKG
"${ADB[@]}" logcat -c
"${ADB[@]}" logcat -v time > "$LOG" 2>&1 &
LOGCAT_PID=$!

mark start;    "${ADB[@]}" shell am start -n $ACT --es mode "$MODE" ${EXTRA[@]+"${EXTRA[@]}"} > /dev/null
wait_log "Initialized \(|Failed to initialize" 120; sleep 3; shot 1_start
mark swipe;    "${ADB[@]}" shell input swipe 300 1200 800 1300 600; sleep 3; shot 2_swiped
mark home;     "${ADB[@]}" shell input keyevent KEYCODE_HOME
wait_log "Surface suspended" 20; sleep 2
mark relaunch; "${ADB[@]}" shell am start -n $ACT --es mode "$MODE" ${EXTRA[@]+"${EXTRA[@]}"} > /dev/null 2>&1
wait_log "Surface resumed|Failed to resume" 20; sleep 3; shot 3_resumed
if [ $ROTATE = 1 ]; then
    mark rotate; "${ADB[@]}" emu rotate > /dev/null; sleep 6; shot 4_rotated
    for _ in 1 2 3; do "${ADB[@]}" emu rotate > /dev/null; done; sleep 4
fi
mark back;     "${ADB[@]}" shell input keyevent KEYCODE_BACK
wait_log "Shutting down" 20; sleep 2; mark end
kill $LOGCAT_PID 2> /dev/null; wait $LOGCAT_PID 2> /dev/null

# Known-harmless driver quirks (Diligent falls back to defaults):
#  - "Failed to enable debug messages": driver lacks GL_KHR_debug
#  - "GL_MAX_ELEMENT_INDEX": emulator GLES translator doesn't implement this ES 3.0 query
ERRORS=$(grep "Diligent Engine: ERROR" "$LOG" | grep -v -E "Failed to enable debug messages|GL_MAX_ELEMENT_INDEX" | grep -c . || true)
CRASHES=$(grep -c -E "SIGSEGV|SIGABRT|Fatal signal|F DEBUG" "$LOG" || true)
echo "== $MODE on $SERIAL: errors=$ERRORS crashes=$CRASHES"
grep -E "TESTSTEP|DiligentSceneDemo|Diligent Engine.*(Surface|Resizing|ERROR)" "$LOG" \
    | sed 's/\x1b\[[0-9;]*m//g' | cut -c7-130
[ "$ERRORS" = 0 ] && [ "$CRASHES" = 0 ]
