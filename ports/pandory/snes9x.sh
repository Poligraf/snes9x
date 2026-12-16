#!/bin/sh
# Snes9x launcher for Pandory DX. Lives in <card>/roms_pandory/scripts/; the emulator is in <card>/pandory/snes9x/.
# Logs to snes9x.log with a "profile:" line every 2 seconds. A file named "nolog" there turns the log off;
# a file named "nothread" draws the picture without the extra thread (try it if the screen stays black);
# a file named "nodrawthread" makes the emulator draw on one core (to compare, or if anything looks wrong).
# To make a launcher for one game: copy this script and set GAME_ROM, e.g. GAME_ROM="../../roms_sfc/My Game.sfc"
GAME_ROM=""
BIN_NAME="snes9x"
GAME_DIR=""
for DIR in \
    "/media/usb0/pandory/snes9x" \
    "/media/sdcard/pandory/snes9x" \
    "/mnt/sdcard/pandory/snes9x" \
    "/media/mmcblk1p1/pandory/snes9x"
do
    if [ -x "${DIR}/${BIN_NAME}" ]; then GAME_DIR="$DIR"; break; fi
done
if [ -z "$GAME_DIR" ]; then echo "ERROR: Could not find ${BIN_NAME}" >&2; exit 1; fi
cd "$GAME_DIR" || exit 1
for GOV in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    echo performance > "$GOV" 2>/dev/null
done
LOG="${GAME_DIR}/snes9x.log"
[ -e "${GAME_DIR}/nolog" ] && LOG=/dev/null
[ -e "${GAME_DIR}/nothread" ] && export S9X_RENDER_THREAD=0
[ -e "${GAME_DIR}/nodrawthread" ] && export S9X_DRAW_THREAD=0
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" > "$LOG"
echo "stack limit: $(ulimit -s), $(grep -E 'MemFree' /proc/meminfo 2>/dev/null)" >> "$LOG"
# Sound (the device's own setup first, then the card the stock system plays on: SDL's "default" can be busy; see
# the README). The emulator also retries and falls back itself; the audio: line says what it was given.
[ -x /usr/bin/av_config_hp.sh ] && /usr/bin/av_config_hp.sh --set-playback internal >/dev/null 2>&1
amixer cset name='Playback Path' 'HP' >/dev/null 2>&1
AUDIODEV=internal; export AUDIODEV
HOLD=""
for P in $(fuser /dev/snd/pcmC*p 2>/dev/null); do # BusyBox fuser: no -v
    case "$P" in *[!0-9]*) continue;; esac
    HOLD="$HOLD $P($(cat /proc/$P/comm 2>/dev/null))"
done
echo "audio: /tmp/alsa_device.cfg = $(cat /tmp/alsa_device.cfg 2>/dev/null), AUDIODEV=$AUDIODEV, card held by:${HOLD:- nobody}" >> "$LOG"
echo "volume: mixer at $(amixer cget name='Master Playback Volume' 2>/dev/null | sed -n 's/.*: values=//p')" >> "$LOG"
if [ -n "$GAME_ROM" ]; then set -- "$GAME_ROM"; fi
HOME="$GAME_DIR" \
S9X_PROFILE=1 \
    ./"$BIN_NAME" "$@" >> "$LOG" 2>&1
EXIT_CODE=$?
echo "${BIN_NAME} exit code: $EXIT_CODE (128 + n: killed by signal n)" >> "$LOG"
exit "$EXIT_CODE"
