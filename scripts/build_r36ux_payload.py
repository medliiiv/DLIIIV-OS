import io
import os
import re
import stat
import tarfile
from pathlib import Path

ARKOS_REPO = Path(r"D:\r36s\r36_ultra_x_backup\arkos4clone_repo")
OUT_DIR = Path(r"D:\r36s\r36_ultra_x_backup\payload_out")
OUT_DIR.mkdir(parents=True, exist_ok=True)
TAR_PATH = OUT_DIR / "r36ux_payload.tar.gz"

R36UX_WS2812_PY = r"""#!/usr/bin/env python3
# Direct /dev/spidev1.0 WS2812B 8-LED controller for R36 Ultra X dual joysticks.
# LEDs 0..3 = Left ring, LEDs 4..7 = Right ring, GRB bit-bang over 8 MHz SPI.
import colorsys
import ctypes
import fcntl
import math
import os
import signal
import struct
import sys
import time

SPI_DEV = "/dev/spidev1.0"
LED_COUNT = 8
SPI_SPEED = 8000000
SPI_IOC_WR_MODE = 0x40016B01
SPI_IOC_WR_BITS_PER_WORD = 0x40016B03
SPI_IOC_WR_MAX_SPEED_HZ = 0x40046B04
SPI_IOC_MESSAGE_1 = 0x40206B00

_STOP = False


def _on_sig(signum, frame):
    global _STOP
    _STOP = True


signal.signal(signal.SIGTERM, _on_sig)
signal.signal(signal.SIGINT, _on_sig)


def parse_hex(s: str):
    s = s.strip().lstrip("#")
    if len(s) != 6:
        return (0, 229, 255)
    try:
        return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16))
    except ValueError:
        return (0, 229, 255)


def clamp_u8(v: float) -> int:
    return max(0, min(255, int(round(v))))


def scale_rgb(rgb, factor: float):
    return (clamp_u8(rgb[0] * factor), clamp_u8(rgb[1] * factor), clamp_u8(rgb[2] * factor))


def encode_frame(pixels) -> bytes:
    buf = bytearray(LED_COUNT * 24 + 1)
    idx = 0
    for r, g, b in pixels:
        for ch in (g, r, b):
            for bit in range(7, -1, -1):
                buf[idx] = 0xFC if ((ch >> bit) & 1) else 0xC0
                idx += 1
    buf[-1] = 0x00
    return bytes(buf)


class SpiWs2812:
    def __init__(self):
        self.fd = os.open(SPI_DEV, os.O_RDWR)
        fcntl.ioctl(self.fd, SPI_IOC_WR_MODE, bytearray(b"\x00"))
        fcntl.ioctl(self.fd, SPI_IOC_WR_BITS_PER_WORD, bytearray(b"\x08"))
        fcntl.ioctl(self.fd, SPI_IOC_WR_MAX_SPEED_HZ, bytearray(struct.pack("<I", SPI_SPEED)))
        self._cbuf = (ctypes.c_uint8 * (LED_COUNT * 24 + 1))()
        self._tx_ptr = ctypes.addressof(self._cbuf)
        self._xfer = bytearray(struct.pack("<QQIIH6B", self._tx_ptr, 0, LED_COUNT * 24, SPI_SPEED, 50, 8, 0, 0, 0, 0, 0))

    def send(self, pixels):
        frame = encode_frame(pixels)
        ctypes.memmove(self._cbuf, frame, len(frame))
        fcntl.ioctl(self.fd, SPI_IOC_MESSAGE_1, self._xfer, True)

    def close(self):
        try:
            os.close(self.fd)
        except OSError:
            pass


def main():
    args = sys.argv[1:]
    style = (args[0] if args else "solid").lower()
    if style == "off":
        c1 = c2 = (0, 0, 0)
        bright = 0.0
    else:
        c1 = parse_hex(args[1]) if len(args) > 1 else (0, 229, 255)
        c2 = parse_hex(args[2]) if len(args) > 2 else c1
        try:
            bright = max(5, min(100, int(args[3] if len(args) > 3 else 80))) / 100.0
        except ValueError:
            bright = 0.80

    spi = SpiWs2812()
    try:
        if style in ("off", "solid"):
            sc1 = scale_rgb(c1, bright)
            sc2 = scale_rgb(c2, bright)
            pixels = [sc1] * 4 + [sc2] * 4
            spi.send(pixels)
            time.sleep(0.002)
            spi.send(pixels)
            return

        t0 = time.monotonic()
        while not _STOP:
            t = time.monotonic() - t0
            if style == "breath":
                wave = 0.08 + 0.92 * (0.5 - 0.5 * math.cos(t * 2.1))
                sc1 = scale_rgb(c1, bright * wave)
                sc2 = scale_rgb(c2, bright * wave)
                pixels = [sc1] * 4 + [sc2] * 4
            elif style == "pulse":
                w1 = 0.12 + 0.88 * (0.5 + 0.5 * math.sin(t * 2.4))
                w2 = 0.12 + 0.88 * (0.5 - 0.5 * math.sin(t * 2.4))
                pixels = [scale_rgb(c1, bright * w1)] * 4 + [scale_rgb(c2, bright * w2)] * 4
            elif style == "chase":
                pos = (t * 6.0) % 4.0
                pixels = []
                for ring, col in ((0, c1), (1, c2)):
                    for i in range(4):
                        d = min((pos - i) % 4.0, (i - pos) % 4.0)
                        w = max(0.10, 1.0 - d * 0.55)
                        pixels.append(scale_rgb(col, bright * w))
            else:  # rainbow / scrolling
                pixels = []
                for i in range(LED_COUNT):
                    hue = (t * 0.25 + i / float(LED_COUNT)) % 1.0
                    rf, gf, bf = colorsys.hsv_to_rgb(hue, 1.0, bright)
                    pixels.append((clamp_u8(rf * 255), clamp_u8(gf * 255), clamp_u8(bf * 255)))
            spi.send(pixels)
            time.sleep(0.032)
    finally:
        spi.close()


if __name__ == "__main__":
    main()
"""

R36UX_RGB_SH = r"""#!/bin/sh
# R36 Ultra X (GRC802-MB V1.1) Dual Joystick Custom RGB LED Controller
# Drives true 24-bit per-ring colors & effects via /dev/spidev1.0 (r36ux_ws2812.py),
# with automatic fallback to native /usr/local/bin/ws2812 and gpio2@ff260000 pins 64/65/66.
CONF_FILE="/etc/r36ux_rgb.conf"
LEGACY_FILE="/etc/r36ux_rgb_mode"
PID_FILE="/run/r36ux_ws2812.pid"
PY_LED="/usr/local/bin/r36ux_ws2812.py"
WS2812_BIN="/usr/local/bin/ws2812"

RGB_STYLE="solid"
RGB_COLOR="00E5FF"
RGB_COLOR2="00E5FF"
RGB_BRIGHTNESS="80"
RGB_NAME="Electric Cyan"

FAV_CYCLE="cyan violet red pink amber emerald cyberpunk fire_ice rainbow breath_cur off"

find_gpio2_base() {
    for chip in /sys/class/gpio/gpiochip*; do
        [ -d "$chip" ] || continue
        lbl=$(cat "$chip/label" 2>/dev/null)
        devpath=$(readlink -f "$chip/device" 2>/dev/null)
        case "$lbl:$devpath" in
            gpio2:*|*:ff260000*)
                cat "$chip/base" 2>/dev/null
                return 0
                ;;
        esac
    done
    echo 64
}

BASE=$(find_gpio2_base)
BLUE=$((BASE + 0))
GREEN=$((BASE + 1))
RED=$((BASE + 2))

export_pin() {
    pin="$1"
    [ -d "/sys/class/gpio/gpio${pin}" ] || echo "$pin" > /sys/class/gpio/export 2>/dev/null || true
    [ -d "/sys/class/gpio/gpio${pin}" ] && echo "out" > "/sys/class/gpio/gpio${pin}/direction" 2>/dev/null || true
}

write_pin() {
    pin="$1"; val="$2"
    export_pin "$pin"
    [ -w "/sys/class/gpio/gpio${pin}/value" ] && echo "$val" > "/sys/class/gpio/gpio${pin}/value" 2>/dev/null || true
}

load_conf() {
    if [ -f "$CONF_FILE" ]; then
        . "$CONF_FILE" 2>/dev/null || true
    elif [ -f "$LEGACY_FILE" ]; then
        lm=$(tr -d ' \t\r\n' < "$LEGACY_FILE" 2>/dev/null)
        [ -n "$lm" ] && apply_preset_vars "$lm"
    fi
    [ -n "$RGB_STYLE" ] || RGB_STYLE="solid"
    [ -n "$RGB_COLOR" ] || RGB_COLOR="00E5FF"
    [ -n "$RGB_COLOR2" ] || RGB_COLOR2="$RGB_COLOR"
    [ -n "$RGB_BRIGHTNESS" ] || RGB_BRIGHTNESS="80"
    [ -n "$RGB_NAME" ] || RGB_NAME="#${RGB_COLOR}"
}

save_conf() {
    cat > "$CONF_FILE" << EOF
RGB_STYLE="$RGB_STYLE"
RGB_COLOR="$RGB_COLOR"
RGB_COLOR2="$RGB_COLOR2"
RGB_BRIGHTNESS="$RGB_BRIGHTNESS"
RGB_NAME="$RGB_NAME"
EOF
    printf '%s\n' "${RGB_STYLE}:${RGB_COLOR}:${RGB_BRIGHTNESS}" > "$LEGACY_FILE" 2>/dev/null || true
}

stop_daemons() {
    if [ -f "$PID_FILE" ]; then
        old_pid=$(tr -dc '0-9' < "$PID_FILE" 2>/dev/null)
        if [ -n "$old_pid" ] && kill -0 "$old_pid" 2>/dev/null; then
            kill -TERM "$old_pid" 2>/dev/null || true
        fi
        rm -f "$PID_FILE" 2>/dev/null || true
    fi
    pkill -TERM -x ws2812 2>/dev/null || true
    pkill -TERM -f "r36ux_ws2812\.py" 2>/dev/null || true
    i=0
    while [ "$i" -lt 6 ] && (pgrep -x ws2812 >/dev/null 2>&1 || pgrep -f "r36ux_ws2812\.py" >/dev/null 2>&1); do
        sleep 0.04
        i=$((i + 1))
    done
    pkill -KILL -x ws2812 2>/dev/null || true
    pkill -KILL -f "r36ux_ws2812\.py" 2>/dev/null || true
}

hex_to_rgb_bits() {
    hex=$(printf '%s' "$1" | tr -dc '0-9A-Fa-f')
    [ "${#hex}" -eq 6 ] || hex="00E5FF"
    r=$(printf '%d' "0x$(printf '%s' "$hex" | cut -c1-2)" 2>/dev/null || echo 0)
    g=$(printf '%d' "0x$(printf '%s' "$hex" | cut -c3-4)" 2>/dev/null || echo 229)
    b=$(printf '%d' "0x$(printf '%s' "$hex" | cut -c5-6)" 2>/dev/null || echo 255)
    rb=0; gb=0; bb=0
    [ "$r" -ge 80 ] && rb=1
    [ "$g" -ge 80 ] && gb=1
    [ "$b" -ge 80 ] && bb=1
    # Map nearest fallback ws2812 legacy preset if custom SPI unavailable
    case "$rb$gb$bb" in
        100) legacy_ws="Red" ;;
        010) legacy_ws="Green" ;;
        001) legacy_ws="Blue" ;;
        110) legacy_ws="Red_Green" ;;
        011) legacy_ws="Green_Blue" ;;
        101) legacy_ws="Blue_Red" ;;
        111) legacy_ws="Red_Green_Blue" ;;
        *)   legacy_ws="Green_Blue" ;;
    esac
}

apply_hw() {
    stop_daemons
    if [ -x /opt/dliiiv/dliiiv-rgb ] && [ "$1" = "__use_native__" ]; then
        return 0
    fi
    if [ "$RGB_STYLE" = "off" ]; then
        if [ -x /opt/dliiiv/dliiiv-rgb ]; then
            /opt/dliiiv/dliiiv-rgb --off >/dev/null 2>&1 || true
        fi
        write_pin "$RED" 0
        write_pin "$GREEN" 0
        write_pin "$BLUE" 0
        if [ -c /dev/spidev1.0 ] && [ -x "$PY_LED" ]; then
            "$PY_LED" off >/dev/null 2>&1 || true
        fi
        return 0
    fi

    if [ -x /opt/dliiiv/dliiiv-rgb ] && [ -c /dev/spidev1.0 ]; then
        setsid /opt/dliiiv/dliiiv-rgb --apply </dev/null >/dev/null 2>&1 &
        return 0
    fi

    hex_to_rgb_bits "$RGB_COLOR"
    write_pin "$RED" "$rb"
    write_pin "$GREEN" "$gb"
    write_pin "$BLUE" "$bb"

    [ -c /dev/spidev1.0 ] || return 0
    if [ -x "$PY_LED" ]; then
        if [ "$RGB_STYLE" = "solid" ]; then
            if "$PY_LED" solid "$RGB_COLOR" "$RGB_COLOR2" "$RGB_BRIGHTNESS" >/dev/null 2>&1; then
                return 0
            fi
        else
            setsid "$PY_LED" "$RGB_STYLE" "$RGB_COLOR" "$RGB_COLOR2" "$RGB_BRIGHTNESS" </dev/null >/dev/null 2>&1 &
            echo "$!" > "$PID_FILE" 2>/dev/null || true
            return 0
        fi
    fi

    if [ -x "$WS2812_BIN" ]; then
        ws_arg="$legacy_ws"
        case "$RGB_STYLE" in
            breath|pulse) ws_arg="Breathing" ;;
            rainbow|chase) ws_arg="Scrolling" ;;
        esac
        bri_word="HIGH"
        [ "$RGB_BRIGHTNESS" -le 35 ] 2>/dev/null && bri_word="LOW"
        [ "$RGB_BRIGHTNESS" -gt 35 ] && [ "$RGB_BRIGHTNESS" -le 70 ] && bri_word="MEDIUM"
        setsid "$WS2812_BIN" "$ws_arg" "$bri_word" </dev/null >/dev/null 2>&1 &
        echo "$!" > "$PID_FILE" 2>/dev/null || true
    fi
}

apply_preset_vars() {
    p="$1"
    case "$p" in
        cyan)       RGB_STYLE="solid";   RGB_COLOR="00E5FF"; RGB_COLOR2="00E5FF"; RGB_NAME="Electric Cyan" ;;
        blue)       RGB_STYLE="solid";   RGB_COLOR="0055FF"; RGB_COLOR2="0055FF"; RGB_NAME="Cobalt Blue" ;;
        ice)        RGB_STYLE="solid";   RGB_COLOR="7AD7FF"; RGB_COLOR2="7AD7FF"; RGB_NAME="Ice Sky" ;;
        green|emerald) RGB_STYLE="solid"; RGB_COLOR="00E676"; RGB_COLOR2="00E676"; RGB_NAME="Emerald Green" ;;
        lime)       RGB_STYLE="solid";   RGB_COLOR="76FF03"; RGB_COLOR2="76FF03"; RGB_NAME="Toxic Lime" ;;
        mint)       RGB_STYLE="solid";   RGB_COLOR="1DE9B6"; RGB_COLOR2="1DE9B6"; RGB_NAME="Mint Teal" ;;
        red)        RGB_STYLE="solid";   RGB_COLOR="FF1744"; RGB_COLOR2="FF1744"; RGB_NAME="Crimson Red" ;;
        lava)       RGB_STYLE="solid";   RGB_COLOR="FF5722"; RGB_COLOR2="FF5722"; RGB_NAME="Lava Orange" ;;
        orange)     RGB_STYLE="solid";   RGB_COLOR="FF7700"; RGB_COLOR2="FF7700"; RGB_NAME="Solar Orange" ;;
        yellow|amber) RGB_STYLE="solid"; RGB_COLOR="FFB300"; RGB_COLOR2="FFB300"; RGB_NAME="Solar Amber" ;;
        gold)       RGB_STYLE="solid";   RGB_COLOR="FFD600"; RGB_COLOR2="FFD600"; RGB_NAME="Golden Sun" ;;
        violet|purple) RGB_STYLE="solid"; RGB_COLOR="9D00FF"; RGB_COLOR2="9D00FF"; RGB_NAME="Neon Violet" ;;
        indigo)     RGB_STYLE="solid";   RGB_COLOR="536DFE"; RGB_COLOR2="536DFE"; RGB_NAME="Deep Indigo" ;;
        pink)       RGB_STYLE="solid";   RGB_COLOR="FF2D95"; RGB_COLOR2="FF2D95"; RGB_NAME="Hot Pink" ;;
        magenta)    RGB_STYLE="solid";   RGB_COLOR="E040FB"; RGB_COLOR2="E040FB"; RGB_NAME="Cyber Magenta" ;;
        rosegold)   RGB_STYLE="solid";   RGB_COLOR="FF80AB"; RGB_COLOR2="FF80AB"; RGB_NAME="Rose Gold" ;;
        white)      RGB_STYLE="solid";   RGB_COLOR="FFFFFF"; RGB_COLOR2="FFFFFF"; RGB_NAME="Arctic White" ;;
        candle)     RGB_STYLE="solid";   RGB_COLOR="FFA84C"; RGB_COLOR2="FFA84C"; RGB_NAME="Warm Candle" ;;
        cyberpunk)  RGB_STYLE="solid";   RGB_COLOR="00E5FF"; RGB_COLOR2="FF2D95"; RGB_NAME="Cyberpunk" ;;
        fire_ice)   RGB_STYLE="solid";   RGB_COLOR="FF1744"; RGB_COLOR2="0066FF"; RGB_NAME="Fire & Ice" ;;
        synthwave)  RGB_STYLE="pulse";   RGB_COLOR="9D00FF"; RGB_COLOR2="FFB300"; RGB_NAME="Synthwave" ;;
        toxic)      RGB_STYLE="pulse";   RGB_COLOR="00E676"; RGB_COLOR2="9D00FF"; RGB_NAME="Toxic Neon" ;;
        sunset)     RGB_STYLE="pulse";   RGB_COLOR="FF5722"; RGB_COLOR2="FF2D95"; RGB_NAME="Sunset" ;;
        portal)     RGB_STYLE="solid";   RGB_COLOR="00E5FF"; RGB_COLOR2="FF7700"; RGB_NAME="Portal Duo" ;;
        breathing|breath_cur) RGB_STYLE="breath"; RGB_NAME="Breathing ($RGB_NAME)" ;;
        scrolling|rainbow) RGB_STYLE="rainbow"; RGB_NAME="Rainbow Spectrum" ;;
        off)        RGB_STYLE="off"; RGB_NAME="Lights Off" ;;
        *)          return 1 ;;
    esac
}

load_conf
cmd="${1:-restore}"
case "$cmd" in
    set)
        apply_preset_vars "${2:-cyan}" || apply_preset_vars cyan
        save_conf
        apply_hw
        ;;
    set-color)
        h1=$(printf '%s' "${2:-00E5FF}" | tr -dc '0-9A-Fa-f' | tr 'a-f' 'A-F')
        h2=$(printf '%s' "${3:-$h1}" | tr -dc '0-9A-Fa-f' | tr 'a-f' 'A-F')
        [ "${#h1}" -eq 6 ] && RGB_COLOR="$h1"
        [ "${#h2}" -eq 6 ] && RGB_COLOR2="$h2" || RGB_COLOR2="$RGB_COLOR"
        RGB_NAME="${4:-Custom #$RGB_COLOR}"
        [ "$RGB_STYLE" = "off" ] || [ "$RGB_STYLE" = "rainbow" ] && RGB_STYLE="solid"
        save_conf
        apply_hw
        ;;
    set-rgb)
        r=$(printf '%d' "${2:-0}" 2>/dev/null || echo 0)
        g=$(printf '%d' "${3:-229}" 2>/dev/null || echo 229)
        b=$(printf '%d' "${4:-255}" 2>/dev/null || echo 255)
        tgt="${5:-both}"
        [ "$r" -lt 0 ] && r=0; [ "$r" -gt 255 ] && r=255
        [ "$g" -lt 0 ] && g=0; [ "$g" -gt 255 ] && g=255
        [ "$b" -lt 0 ] && b=0; [ "$b" -gt 255 ] && b=255
        hex=$(printf '%02X%02X%02X' "$r" "$g" "$b")
        if [ "$tgt" = "1" ]; then
            RGB_COLOR="$hex"; RGB_NAME="Custom Dual (#${RGB_COLOR}/#${RGB_COLOR2})"
        elif [ "$tgt" = "2" ]; then
            RGB_COLOR2="$hex"; RGB_NAME="Custom Dual (#${RGB_COLOR}/#${RGB_COLOR2})"
        else
            RGB_COLOR="$hex"; RGB_COLOR2="$hex"; RGB_NAME="Custom RGB($r,$g,$b)"
        fi
        [ "$RGB_STYLE" = "off" ] || [ "$RGB_STYLE" = "rainbow" ] && RGB_STYLE="solid"
        save_conf
        apply_hw
        ;;
    set-style)
        case "$2" in
            solid|breath|pulse|chase|rainbow|off) RGB_STYLE="$2" ;;
        esac
        save_conf
        apply_hw
        ;;
    set-brightness)
        br=$(printf '%d' "${2:-80}" 2>/dev/null || echo 80)
        [ "$br" -lt 10 ] && br=10
        [ "$br" -gt 100 ] && br=100
        RGB_BRIGHTNESS="$br"
        save_conf
        apply_hw
        ;;
    cycle)
        cur_tag=""
        for p in cyan violet red pink amber emerald cyberpunk fire_ice rainbow; do
            old_s="$RGB_STYLE"; old_c="$RGB_COLOR"; old_c2="$RGB_COLOR2"; old_n="$RGB_NAME"
            apply_preset_vars "$p"
            if [ "$RGB_STYLE" = "$old_s" ] && [ "$RGB_COLOR" = "$old_c" ] && [ "$RGB_COLOR2" = "$old_c2" ]; then
                cur_tag="$p"
            fi
            RGB_STYLE="$old_s"; RGB_COLOR="$old_c"; RGB_COLOR2="$old_c2"; RGB_NAME="$old_n"
        done
        [ "$RGB_STYLE" = "off" ] && cur_tag="off"
        nxt="cyan"
        if [ -n "$cur_tag" ]; then
            found=0
            for p in $FAV_CYCLE; do
                if [ "$found" = "1" ]; then nxt="$p"; break; fi
                [ "$p" = "$cur_tag" ] && found=1
            done
        fi
        apply_preset_vars "$nxt" || apply_preset_vars cyan
        save_conf
        apply_hw
        ;;
    restore)
        apply_hw
        ;;
    get)
        echo "${RGB_NAME} | ${RGB_STYLE} | ${RGB_BRIGHTNESS}%"
        ;;
    status)
        echo "Name=$RGB_NAME Style=$RGB_STYLE Color1=#$RGB_COLOR Color2=#$RGB_COLOR2 Brightness=${RGB_BRIGHTNESS}% GPIO=${BASE} SPI=$([ -c /dev/spidev1.0 ] && echo yes || echo no)"
        ;;
    *)
        echo "Usage: $0 {set <preset>|set-color <HEX> [HEX2]|set-rgb <R> <G> <B> [1|2|both]|set-style <solid|breath|pulse|chase|rainbow|off>|set-brightness <10-100>|cycle|restore|get|status}"
        exit 1
        ;;
esac
"""

R36UX_RGB_HOTKEY_PY = r"""#!/usr/bin/env python3
# Zero-CPU blocking evdev listener for FN + L3 RGB color cycling.
import glob
import os
import struct
import subprocess
import time

# Standard 64-bit struct input_event: (tv_sec i64, tv_usec i64, type u16, code u16, value i32)
EVENT_FORMAT = "<qqHHi"
EVENT_SIZE = struct.calcsize(EVENT_FORMAT)
EV_KEY = 1

# Verified against rk3326-r36ultrax-linux.dtb:
# sw13 GPIO BTN_F = 708 (0x2c4), sw12 BTN_THUMBL = 706 (0x2c2)
FN_CODES = {708, 316}
L3_CODES = {706, 317}
R3_CODES = {707, 318}
RGB_NATIVE = "/opt/dliiiv/dliiiv-rgb"
RGB_SCRIPT = "/usr/local/bin/r36ux_rgb.sh"
PREFERRED_DEV = "/dev/input/by-path/platform-odroidgo3-joypad-event-joystick"


def find_joypad_device():
    if os.path.exists(PREFERRED_DEV):
        return PREFERRED_DEV
    for sys_name in sorted(glob.glob("/sys/class/input/event*/device/name")):
        try:
            with open(sys_name, "r", encoding="utf-8", errors="ignore") as f:
                name = f.read().strip().lower()
            if any(tok in name for tok in ("go-super", "odroidgo", "joypad", "gamepad")):
                ev_name = sys_name.split("/")[4]
                dev_path = f"/dev/input/{ev_name}"
                if os.path.exists(dev_path):
                    return dev_path
        except OSError:
            pass
    return None


def trigger_rgb(arg_native, arg_sh):
    if os.path.exists(RGB_NATIVE):
        subprocess.run([RGB_NATIVE, arg_native], check=False)
    else:
        subprocess.run([RGB_SCRIPT, arg_sh], check=False)


def main():
    trigger_rgb("--apply", "restore")
    fn_held = False
    last_cycle = 0.0
    while True:
        dev = find_joypad_device()
        if not dev:
            time.sleep(1.5)
            continue
        fd = -1
        try:
            fd = os.open(dev, os.O_RDONLY)
            fn_held = False
            while True:
                data = os.read(fd, EVENT_SIZE)
                if len(data) != EVENT_SIZE:
                    break
                _, _, ev_type, ev_code, ev_val = struct.unpack(EVENT_FORMAT, data)
                if ev_type != EV_KEY:
                    continue
                if ev_code in FN_CODES:
                    fn_held = ev_val != 0
                elif ev_code in L3_CODES and ev_val == 1 and fn_held:
                    now = time.monotonic()
                    if now - last_cycle >= 0.18:
                        last_cycle = now
                        trigger_rgb("--cycle", "cycle")
                elif ev_code in R3_CODES and ev_val == 1 and fn_held:
                    now = time.monotonic()
                    if now - last_cycle >= 0.25:
                        last_cycle = now
                        trigger_rgb("--toggle", "cycle")
        except OSError:
            time.sleep(1.5)
        finally:
            if fd >= 0:
                try:
                    os.close(fd)
                except OSError:
                    pass


if __name__ == "__main__":
    main()
"""

R36UX_RGB_SERVICE = """[Unit]
Description=R36 Ultra X RGB Joystick LED Controller and FN+L3 Hotkey
DefaultDependencies=no
After=local-fs.target systemd-udevd.service

[Service]
Type=simple
KillMode=process
ExecStart=/usr/bin/python3 /usr/local/bin/r36ux_rgb_hotkey.py
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
"""

ES_STATUS_SERVICE = """[Unit]
Description=EmulationStation WiFi Status Daemon
After=network.target

[Service]
Type=simple
ExecStart=/usr/local/bin/es-status-daemon.sh
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
"""

SYSCTL_ZRAM_CONF = """# R36 Ultra X (1GB RAM + Pure zRAM, Zero SD Swapfile)
# Disable swap cluster read-ahead (0) so zRAM decompresses single pages on demand
vm.page-cluster = 0
vm.swappiness = 100
vm.vfs_cache_pressure = 50
-vm.watermark_scale_factor = 125
"""

ZRAM_CONF = """ENABLED=1
ALGORITHM=zstd
SIZE=1073741824
"""

RGB_MENU_SH = r"""#!/bin/bash
# DLIIIV RGB Studio (Native 1024x768 60FPS Hardware Controller)
sudo chmod 666 /dev/tty1 /dev/spidev1.0 /dev/uinput /dev/dri/* 2>/dev/null || true
export SDL_VIDEODRIVER=kmsdrm
export SDL_AUDIODRIVER=alsa
export ALSOFT_DRIVERS=alsa
exec /opt/dliiiv/dliiiv-os --tab rgb
"""

_LEGACY_DIALOG_UNUSED = r"""
# Retained reference only

sudo chmod 666 /dev/tty1 2>/dev/null || true
sudo chmod 666 /dev/uinput 2>/dev/null || true
printf "\e[?25l" > /dev/tty1 2>/dev/null || true

TMP_GPTK="/tmp/r36ux_rgb_menu.gptk"
cat > "$TMP_GPTK" << 'EOF'
up = up
down = down
left = left
right = right
a = enter
b = esc
start = enter
select = esc
EOF

GPTOKEYB_BIN=""
for cand in /opt/inttools/gptokeyb /usr/local/bin/gptokeyb /roms/ports/PortMaster/gptokeyb; do
    if [ -x "$cand" ]; then
        GPTOKEYB_BIN="$cand"
        break
    fi
done

if [ -x "$GPTOKEYB_BIN" ]; then
    export SDL_GAMECONTROLLERCONFIG_FILE="/opt/inttools/gamecontrollerdb.txt"
    [ -f "$SDL_GAMECONTROLLERCONFIG_FILE" ] || unset SDL_GAMECONTROLLERCONFIG_FILE
    pgrep -f "gptokeyb.*rgb_menu" | xargs -r sudo kill -9 2>/dev/null || true
    "$GPTOKEYB_BIN" -1 "rgb_menu" -c "$TMP_GPTK" >/dev/null 2>&1 &
    GPTK_PID=$!
fi

cleanup() {
    [ -n "$GPTK_PID" ] && kill -9 "$GPTK_PID" 2>/dev/null || true
    rm -f "$TMP_GPTK" 2>/dev/null || true
    printf "\033c" > /dev/tty1 2>/dev/null || true
}
trap cleanup EXIT

RGB_CTL="/usr/local/bin/r36ux_rgb.sh"
CONF="/etc/r36ux_rgb.conf"

menu_presets() {
    c=$(dialog --backtitle "R36 Ultra X RGB Studio | Quick Cycle: FN + L3" \
        --title "18 Designer Color Presets" --clear --cancel-label "Back" \
        --menu "Pick any color preset:" 20 58 12 \
        "cyan"     "Electric Cyan (#00E5FF)" \
        "ice"      "Ice Sky (#7AD7FF)" \
        "blue"     "Cobalt Blue (#0055FF)" \
        "indigo"   "Deep Indigo (#536DFE)" \
        "violet"   "Neon Violet (#9D00FF)" \
        "magenta"  "Cyber Magenta (#E040FB)" \
        "pink"     "Hot Pink (#FF2D95)" \
        "rosegold" "Rose Gold (#FF80AB)" \
        "red"      "Crimson Red (#FF1744)" \
        "lava"     "Lava Orange (#FF5722)" \
        "orange"   "Solar Orange (#FF7700)" \
        "amber"    "Solar Amber (#FFB300)" \
        "gold"     "Golden Sun (#FFD600)" \
        "lime"     "Toxic Lime (#76FF03)" \
        "emerald"  "Emerald Green (#00E676)" \
        "mint"     "Mint Teal (#1DE9B6)" \
        "candle"   "Warm Candle (#FFA84C)" \
        "white"    "Arctic White (#FFFFFF)" \
        2>&1 >/dev/tty1)
    [ $? -eq 0 ] && [ -n "$c" ] && sudo "$RGB_CTL" set "$c"
}

menu_duals() {
    c=$(dialog --backtitle "R36 Ultra X RGB Studio | Independent Left & Right Rings" \
        --title "Dual-Ring Split Themes" --clear --cancel-label "Back" \
        --menu "Left Stick + Right Stick color pairs:" 16 60 7 \
        "cyberpunk" "Cyberpunk (Electric Cyan + Hot Pink)" \
        "fire_ice"  "Fire & Ice (Crimson Red + Cobalt Blue)" \
        "synthwave" "Synthwave Pulse (Neon Violet + Amber)" \
        "toxic"     "Toxic Neon Pulse (Emerald + Violet)" \
        "sunset"    "Sunset Pulse (Lava Orange + Hot Pink)" \
        "portal"    "Portal Duo (Cyan + Solar Orange)" \
        2>&1 >/dev/tty1)
    [ $? -eq 0 ] && [ -n "$c" ] && sudo "$RGB_CTL" set "$c"
}

mixer_ring() {
    tgt="$1"
    label="$2"
    [ -f "$CONF" ] && . "$CONF" 2>/dev/null || true
    hex="$RGB_COLOR"
    [ "$tgt" = "2" ] && hex="$RGB_COLOR2"
    [ "${#hex}" -eq 6 ] || hex="00E5FF"
    r=$(printf '%d' "0x$(echo "$hex" | cut -c1-2)" 2>/dev/null || echo 0)
    g=$(printf '%d' "0x$(echo "$hex" | cut -c3-4)" 2>/dev/null || echo 229)
    b=$(printf '%d' "0x$(echo "$hex" | cut -c5-6)" 2>/dev/null || echo 255)
    while true; do
        cur_hex=$(printf '%02X%02X%02X' "$r" "$g" "$b")
        act=$(dialog --backtitle "Live Preview Active on Joystick Rings (#$cur_hex)" \
            --title "Custom Mixer: $label | R:$r G:$g B:$b" --clear --cancel-label "Done" \
            --menu "Select a channel adjustment (updates LEDs live):" 19 60 11 \
            "r+15"  "Red   +15  (Now: $r)" \
            "r+45"  "Red   +45" \
            "r-15"  "Red   -15" \
            "g+15"  "Green +15  (Now: $g)" \
            "g+45"  "Green +45" \
            "g-15"  "Green -15" \
            "b+15"  "Blue  +15  (Now: $b)" \
            "b+45"  "Blue  +45" \
            "b-15"  "Blue  -15" \
            "max"   "Boost Highlight (#FFFFFF -> Pure White)" \
            "save"  "Save & Return" \
            2>&1 >/dev/tty1)
        [ $? -ne 0 ] || [ "$act" = "save" ] && break
        case "$act" in
            r+15) r=$((r + 15)) ;; r+45) r=$((r + 45)) ;; r-15) r=$((r - 15)) ;;
            g+15) g=$((g + 15)) ;; g+45) g=$((g + 45)) ;; g-15) g=$((g - 15)) ;;
            b+15) b=$((b + 15)) ;; b+45) b=$((b + 45)) ;; b-15) b=$((b - 15)) ;;
            max)  r=255; g=255; b=255 ;;
        esac
        [ "$r" -gt 255 ] && r=255; [ "$r" -lt 0 ] && r=0
        [ "$g" -gt 255 ] && g=255; [ "$g" -lt 0 ] && g=0
        [ "$b" -gt 255 ] && b=255; [ "$b" -lt 0 ] && b=0
        sudo "$RGB_CTL" set-rgb "$r" "$g" "$b" "$tgt"
    done
    sudo "$RGB_CTL" set-rgb "$r" "$g" "$b" "$tgt"
}

menu_effects() {
    c=$(dialog --backtitle "R36 Ultra X RGB Studio" \
        --title "Lighting Effects" --clear --cancel-label "Back" \
        --menu "Choose animation style:" 16 58 6 \
        "solid"   "Solid Steady Glow (0% Idle CPU)" \
        "breath"  "Smooth Breathing Wave (Custom Color)" \
        "pulse"   "Dual-Ring Crossfade Pulse" \
        "chase"   "Orbital Rotating Comet Chase" \
        "rainbow" "Full-Spectrum Rainbow Flow" \
        "off"     "Turn Lights Off (Stealth)" \
        2>&1 >/dev/tty1)
    [ $? -eq 0 ] && [ -n "$c" ] && sudo "$RGB_CTL" set-style "$c"
}

menu_brightness() {
    c=$(dialog --backtitle "R36 Ultra X RGB Studio" \
        --title "LED Brightness" --clear --cancel-label "Back" \
        --menu "Choose brightness level:" 15 52 5 \
        "100" "100% Full Studio Glow" \
        "75"  "75% Bright (Recommended)" \
        "50"  "50% Balanced Night Mode" \
        "25"  "25% Soft Ambient" \
        "10"  "10% Stealth Glow" \
        2>&1 >/dev/tty1)
    [ $? -eq 0 ] && [ -n "$c" ] && sudo "$RGB_CTL" set-brightness "$c"
}

while true; do
    CUR_STATUS=$(sudo "$RGB_CTL" get 2>/dev/null || echo "Electric Cyan | solid | 80%")
    TOP=$(dialog --backtitle "R36 Ultra X RGB Studio | Quick Toggle: FN + L3" \
        --title "RGB Lights: $CUR_STATUS" --clear --cancel-label "Exit" \
        --menu "Customize Joystick RGB Color, Effect & Brightness:" 17 62 8 \
        "1" "Color Presets (18 Designer Shades)" \
        "2" "Dual-Ring Combos (Split Left / Right)" \
        "3" "Custom RGB Mixer - Both Rings (0-255 Live)" \
        "4" "Custom RGB Mixer - Left Ring Only" \
        "5" "Custom RGB Mixer - Right Ring Only" \
        "6" "Lighting Effects (Solid/Breath/Pulse/Chase/Rainbow)" \
        "7" "Brightness (10% - 100%)" \
        "8" "Lights Off (Stealth / Max Battery)" \
        2>&1 >/dev/tty1)
    [ $? -ne 0 ] && break
    case "$TOP" in
        1) menu_presets ;;
        2) menu_duals ;;
        3) mixer_ring both "Both Rings" ;;
        4) mixer_ring 1 "Left Stick Ring" ;;
        5) mixer_ring 2 "Right Stick Ring" ;;
        6) menu_effects ;;
        7) menu_brightness ;;
        8) sudo "$RGB_CTL" set off ;;
    esac
done
exit 0
"""

ALSOFT_CONF = r"""[general]
drivers = alsa
frequency = 44100
channels = stereo
sample-type = int16
resampler = cubic
period_size = 512
periods = 3

[alsa]
device = default
capture = default
mmap = false
"""

DLIIIV_LAUNCH_SH = r"""#!/bin/bash
# DLIIIV OS Primary Boot Launcher (Clean 1024x768 Obsidian Interface)
# Falls back to original EmulationStation if /opt/dliiiv/.use_emulationstation exists or dliiiv-os crashes.
export HOME="${HOME:-/home/ark}"
export USER="${USER:-ark}"

find_es_orig() {
    for c in \
        "/usr/bin/emulationstation/emulationstation.sh.es_orig" \
        "/usr/bin/emulationstation/emulationstation.es_orig" \
        "/opt/dliiiv/es_orig.sh"; do
        if [ -x "$c" ]; then
            echo "$c"
            return 0
        fi
    done
    return 1
}

if [ -f /opt/dliiiv/.use_emulationstation ]; then
    orig="$(find_es_orig)"
    [ -n "$orig" ] && exec "$orig" "$@"
fi

sudo chmod 666 /dev/tty1 /dev/uinput /dev/spidev1.0 /dev/mpp_service /dev/dri/* 2>/dev/null || true
printf '\033c' > /dev/tty1 2>/dev/null || true

export SDL_VIDEODRIVER=kmsdrm
export SDL_AUDIODRIVER=alsa
export ALSOFT_DRIVERS=alsa
export SDL_GAMECONTROLLERCONFIG_FILE="/roms/ports/PortMaster/gamecontrollerdb.txt"

/opt/dliiiv/dliiiv-os "$@"
rc=$?

# Safe fallback only on abnormal fatal crash or if user toggled Legacy ES
if [ -f /opt/dliiiv/.use_emulationstation ] || { [ "$rc" -ne 0 ] && [ "$rc" -ne 130 ] && [ "$rc" -ne 143 ]; }; then
    orig="$(find_es_orig)"
    [ -n "$orig" ] && exec "$orig" "$@"
fi
exit "$rc"
"""

DLIIIV_RUN_ROM_SH = r"""#!/bin/bash
# Canonical DLIIIV OS -> ArkOS/dArkOS ROM & Port Runner
# Args: $1=sys_id  $2=cmd_tmpl  $3=def_em  $4=def_core  $5=rom_path
SYS_ID="$1"
CMD_TMPL="$2"
EM="$3"
CORE="$4"
ROM="$5"

[ -n "$ROM" ] || exit 1
export ALSOFT_DRIVERS=alsa
export SDL_AUDIODRIVER=alsa

sudo chmod 666 /dev/tty1 /dev/uinput /dev/mpp_service /dev/dri/* 2>/dev/null || true
printf '\033c' > /dev/tty1 2>/dev/null || true

# On 4.4.* kernel (Mali-G31 r13p0), Vulkan is unavailable -> use GL backend cleanly
case "$(uname -r)" in
    4.4.*)
        [ "$EM" = "standalone-vulkan" ] && EM="standalone"
        [ "$EM" = "standalone-2021-vulkan" ] && EM="standalone-2021"
        ;;
esac

# Verify RetroArch core exists; fall back smartly if a custom name isn't installed
if [ "$EM" = "retroarch" ] || [ "$EM" = "retroarch32" ]; then
    CDIR="/home/ark/.config/${EM}/cores"
    if [ -n "$CORE" ] && [ ! -f "${CDIR}/${CORE}_libretro.so" ]; then
        for alt in mgba gpsp snes9x snes9x2010 nestopia fceumm pcsx_rearmed_neon pcsx_rearmed genesis_plus_gx picodrive gambatte fbneo mame2003_plus parallel_n64 mupen64plus_next mednafen_pce_fast; do
            if [ -f "${CDIR}/${alt}_libretro.so" ]; then
                case "$SYS_ID:$alt" in
                    gba:mgba|gba:gpsp|snes:snes9x*|nes:nestopia|nes:fceumm|psx:pcsx_*|megadrive:genesis_plus_gx|megadrive:picodrive|genesis:genesis_plus_gx|gb:gambatte|gbc:gambatte|arcade:fbneo|fbneo:fbneo|mame*:mame2003_plus|n64:parallel_n64|n64:mupen64plus*|pcengine:mednafen_pce_fast)
                        CORE="$alt"
                        break
                        ;;
                esac
            fi
        done
    fi
fi

# Direct executable scripts (.sh ports / tools)
if [ "$SYS_ID" = "ports" ] || [[ "$ROM" == *.sh ]]; then
    sudo perfmax ondemand "$ROM" >/dev/null 2>&1 || true
    chmod +x "$ROM" 2>/dev/null || true
    nice -n -19 bash "$ROM"
    rc=$?
    sudo perfnorm >/dev/null 2>&1 || true
    printf '\033c' > /dev/tty1 2>/dev/null || true
    exit "$rc"
fi

# Build command cleanly substituting tokens & keeping "$ROM" strictly quoted
CMD="$CMD_TMPL"
CMD="${CMD//%GOVERNOR%/ondemand}"
CMD="${CMD//%EMULATOR%/$EM}"
CMD="${CMD//%CORE%/$CORE}"
CMD="${CMD//%ROM%/\"\$ROM\"}"

eval "$CMD"
rc=$?
printf '\033c' > /dev/tty1 2>/dev/null || true
exit "$rc"
"""

MEDIAPLAYER_SH = r"""#!/bin/bash
# DLIIIV Cinema Fullscreen Video Player (1024x768 hardware-scaled + .srt/.ass + Gamepad)
VIDEO="$1"
SUB="$2"
[ -f "$VIDEO" ] || exit 1

sudo chmod 666 /dev/tty1 /dev/uinput /dev/mpp_service /dev/dri/* 2>/dev/null || true
printf '\033c' > /dev/tty1 2>/dev/null || true

VF="scale=1024:768:force_original_aspect_ratio=decrease,pad=1024:768:(ow-iw)/2:(oh-ih)/2"
if [ -n "$SUB" ] && [ -f "$SUB" ]; then
    ESC_SUB=$(printf '%s' "$SUB" | sed "s/'/\\\\\\\\'/g; s/:/\\\\:/g")
    VF="${VF},subtitles='${ESC_SUB}'"
fi

GP="/opt/system/Tools/PortMaster/gptokeyb"
[ -x "$GP" ] || GP="/roms/ports/PortMaster/gptokeyb"
GPTK_PID=""
if [ -x "$GP" ] && [ -f /opt/dliiiv/dliiiv_video.gptk ]; then
    sudo "$GP" -sudokill "ffplay" -c "/opt/dliiiv/dliiiv_video.gptk" >/dev/null 2>&1 &
    GPTK_PID=$!
fi

export SDL_VIDEODRIVER=kmsdrm
export SDL_AUDIODRIVER=alsa
ffplay -nostdin -loglevel quiet -fs -autoexit -vf "$VF" "$VIDEO"

[ -n "$GPTK_PID" ] && sudo kill -9 "$GPTK_PID" 2>/dev/null || true
sudo pkill -9 -f "gptokeyb.*ffplay" 2>/dev/null || true
printf '\033c' > /dev/tty1 2>/dev/null || true
"""

DLIIIV_VIDEO_GPTK = """back = q
start = q
b = q
a = space
up = up
down = down
left = left
right = right
l1 = pageup
r1 = pagedown
"""

RGB_SLEEP_HOOK = """#!/bin/sh
case "$1" in
    pre)
        /opt/dliiiv/dliiiv-rgb --off >/dev/null 2>&1 || /usr/local/bin/r36ux_rgb.sh set off >/dev/null 2>&1 || true
        ;;
    post)
        /opt/dliiiv/dliiiv-rgb --apply >/dev/null 2>&1 || /usr/local/bin/r36ux_rgb.sh restore >/dev/null 2>&1 || true
        ;;
esac
"""

RGB_SHUTDOWN_HOOK = """#!/bin/sh
/opt/dliiiv/dliiiv-rgb --off >/dev/null 2>&1 || true
"""

DLIIIV_MEDIA_SH = r"""#!/bin/bash
sudo chmod 666 /dev/tty1 /dev/spidev1.0 /dev/uinput /dev/dri/* 2>/dev/null || true
export SDL_VIDEODRIVER=kmsdrm
export SDL_AUDIODRIVER=alsa
export ALSOFT_DRIVERS=alsa
exec /opt/dliiiv/dliiiv-os --tab music
"""

SWITCH_DLIIIV_SH = r"""#!/bin/bash
sudo rm -f /opt/dliiiv/.use_emulationstation 2>/dev/null || true
sudo systemctl restart emulationstation
"""

TIMIDITY_CFG = r"""soundfont /usr/share/sounds/sf2/default.sf2
"""

FASTBOOT_CONF = r"""[Manager]
DefaultTimeoutStartSec=10s
DefaultTimeoutStopSec=5s
"""


def build_patched_clone_sh() -> str:
    src = (ARKOS_REPO / "boot/dArkOS/clone.sh").read_text(encoding="utf-8")
    # 1. Remove blocking sleep 5 in first_boot / dtb_changed
    src = src.replace("    sleep 5\n", "    sleep 0\n")
    src = src.replace("      sleep 5\n", "      sleep 0\n")
    src = src.replace("    sleep 2\n", "    sleep 0\n")

    # 2. Protect SDL2/SDL3 libraries from being removed when .quirks/rotate/ is not present
    old_sdl_block = """  # 删除目标位置的符号链接（如果存在）
  rm -f "$sdl2_64" "$sdl2_32" "$sdl3_64" "$sdl3_32" 2>/dev/null || true
  
  # 复制实际文件
  cp_if_exists "$src2_64" "$sdl2_64" "yes" || true
  cp_if_exists "$src2_32" "$sdl2_32" "yes" || true
  cp_if_exists "$src3_64" "$sdl3_64" "yes" || true
  cp_if_exists "$src3_32" "$sdl3_32" "yes" || true"""
    new_sdl_block = """  # Safe guarded SDL copy: never delete existing system libs unless source exists
  [[ -e "$src2_64" ]] && { rm -f "$sdl2_64" 2>/dev/null || true; cp_if_exists "$src2_64" "$sdl2_64" "yes" || true; }
  [[ -e "$src2_32" ]] && { rm -f "$sdl2_32" 2>/dev/null || true; cp_if_exists "$src2_32" "$sdl2_32" "yes" || true; }
  [[ -e "$src3_64" ]] && { rm -f "$sdl3_64" 2>/dev/null || true; cp_if_exists "$src3_64" "$sdl3_64" "yes" || true; }
  [[ -e "$src3_32" ]] && { rm -f "$sdl3_32" 2>/dev/null || true; cp_if_exists "$src3_32" "$sdl3_32" "yes" || true; }"""
    assert old_sdl_block in src, "Expected SDL block not found in clone.sh"
    src = src.replace(old_sdl_block, new_sdl_block, 1)

    # Also guard symlink rebuild so broken links are never created if $sdl*_xx doesn't exist
    old_sym = """  # 64-bit links
  ln -sf "$(basename $sdl2_64)" "$sdl2_64_dir/libSDL2-2.0.so.0" && msg "  Created: libSDL2-2.0.so.0 -> $(basename $sdl2_64)" || warn "  Failed: libSDL2-2.0.so.0\""""
    assert old_sym in src, "Expected symlink block not found"
    src = src.replace('  ln -sf "$(basename $sdl2_64)"', '  [[ -e "$sdl2_64" ]] && ln -sf "$(basename $sdl2_64)"', 1)
    src = src.replace('  ln -sf "$(basename $sdl3_64)"', '  [[ -e "$sdl3_64" ]] && ln -sf "$(basename $sdl3_64)"', 1)
    src = src.replace('  ln -sf "$(basename $sdl2_32)"', '  [[ -e "$sdl2_32" ]] && ln -sf "$(basename $sdl2_32)"', 1)
    src = src.replace('  ln -sf "$(basename $sdl3_32)"', '  [[ -e "$sdl3_32" ]] && ln -sf "$(basename $sdl3_32)"', 1)

    # 3. Preserve tuned es_settings.cfg & retroarch FN=16 if already configured by autorun.sh
    src = src.replace(
        "  if [[ -d \"$QUIRKS_DIR\" ]]; then\n",
        "  if [[ -d \"$QUIRKS_DIR\" ]]; then\n    if [[ -f /etc/.darkos_r36ux_ready_v3 || -f /etc/.darkos_r36ux_ready_v2 || -f /etc/.darkos_r36ux_ready_v1 ]]; then msg 'Preserving Ultra X optimized configs'; return 0; fi\n",
        1,
    )

    return src.replace("\r\n", "\n")


def add_bytes(tf: tarfile.TarFile, arcname: str, data: bytes, mode: int = 0o644):
    ti = tarfile.TarInfo(name=arcname)
    ti.size = len(data)
    ti.mode = mode
    ti.uid = 0
    ti.gid = 0
    ti.uname = "root"
    ti.gname = "root"
    tf.addfile(ti, io.BytesIO(data))


def add_text(tf: tarfile.TarFile, arcname: str, text: str, mode: int = 0o644):
    add_bytes(tf, arcname, text.replace("\r\n", "\n").encode("utf-8"), mode=mode)


def add_file(tf: tarfile.TarFile, src: Path, arcname: str, mode: int = None):
    data = src.read_bytes()
    if src.suffix in (".sh", ".py", ".service", ".rules", ".conf", ".glsl", ".glslp", ".ini") or src.name == "mali-select":
        data = data.replace(b"\r\n", b"\n")
    if mode is None:
        mode = 0o755 if src.suffix in (".sh", ".py", ".ko") or "bin" in arcname or "sbin" in arcname else 0o644
    add_bytes(tf, arcname, data, mode=mode)


def git_blob_text(rel_path: str) -> str:
    import subprocess
    out = subprocess.check_output(
        ["git", "-C", str(ARKOS_REPO), "show", f"HEAD:{rel_path}"],
        text=True,
        errors="replace",
    )
    return out.replace("\r\n", "\n")


def main():
    patched_clone = build_patched_clone_sh()
    (OUT_DIR / "clone.sh").write_bytes(patched_clone.encode("utf-8"))
    (OUT_DIR / "RGB Joystick Lights.sh").write_bytes(RGB_MENU_SH.replace("\r\n", "\n").encode("utf-8"))

    # Clean ogage.happy5.conf (exact Rust ogage keys: HOTKEY=BTN_TRIGGER_HAPPY5, VOLUME_UP/DOWN, etc.)
    ogage_conf = git_blob_text("rootfs/dArkOS/home/ark/.quirks/ogage.happy5.conf")
    if not ogage_conf.endswith("\n"):
        ogage_conf += "\n"
    asoundrc_txt = git_blob_text("rootfs/dArkOS/home/ark/.quirks/asoundrc")
    asoundrc_txt = asoundrc_txt.replace("period_size 1024", "period_size 512").replace("buffer_size 4096", "buffer_size 2048")
    batt_conf_txt = git_blob_text("rootfs/dArkOS/etc/batteryplus/batteryplus.conf")
    if not batt_conf_txt.endswith("\n"):
        batt_conf_txt += "\n"
    es_status_sh = git_blob_text("rootfs/dArkOS/usr/local/bin/es-status-daemon.sh")
    zram_setup_sh = git_blob_text("rootfs/dArkOS/usr/local/bin/zram-setup.sh")

    # Patched 60-sd-readahead.rules -> 2048 KB
    ra_rules = (
        "# Read ahead 2048 KB on SD cards for maximum Ultra X sequential load speed\n"
        'ACTION=="add|change", SUBSYSTEM=="block", KERNEL=="mmcblk[0-9]", ATTR{queue/read_ahead_kb}="2048"\n'
    )

    count = 0
    with tarfile.open(TAR_PATH, "w:gz", compresslevel=6) as tf:
        # 1. All 4.4.189 kernel modules + metadata
        mod_root = ARKOS_REPO / "rootfs/dArkOS/usr/lib/modules/4.4.189"
        for p in sorted(mod_root.rglob("*")):
            if p.is_file():
                rel = p.relative_to(mod_root).as_posix()
                add_file(tf, p, f"stage/modules/4.4.189/{rel}", mode=0o644)
                count += 1

        # 2. rk915 firmware
        add_file(tf, ARKOS_REPO / "rootfs/dArkOS/usr/lib/firmware/rk915_fw.bin", "stage/firmware/rk915_fw.bin", mode=0o644)
        add_file(tf, ARKOS_REPO / "rootfs/dArkOS/usr/lib/firmware/rk915_patch.bin", "stage/firmware/rk915_patch.bin", mode=0o644)
        add_text(tf, "stage/etc/modules-load.d/rk915.conf", "rk915\n", mode=0o644)
        count += 3

        # 3. Hardware detection, hotkey, battery, ws2812, mali, es-status, zram + custom RGB suite
        for name in ("console_detect", "ogage", "batteryplus", "ws2812"):
            add_file(tf, ARKOS_REPO / f"rootfs/dArkOS/usr/local/bin/{name}", f"stage/bin/{name}", mode=0o755)
            count += 1
        add_file(tf, ARKOS_REPO / "rootfs/dArkOS/usr/local/sbin/mali-select", "stage/sbin/mali-select", mode=0o755)
        add_text(tf, "stage/bin/r36ux_rgb.sh", R36UX_RGB_SH, mode=0o755)
        add_text(tf, "stage/bin/r36ux_ws2812.py", R36UX_WS2812_PY, mode=0o755)
        add_text(tf, "stage/bin/r36ux_rgb_hotkey.py", R36UX_RGB_HOTKEY_PY, mode=0o755)
        add_text(tf, "stage/bin/es-status-daemon.sh", es_status_sh, mode=0o755)
        add_text(tf, "stage/bin/zram-setup.sh", zram_setup_sh, mode=0o755)
        add_text(tf, "stage/tools/RGB Joystick Lights.sh", RGB_MENU_SH, mode=0o755)
        count += 7

        # 4. Systemd units, fastboot timeout, OpenAL/TiMidity & zram/batteryplus configs
        add_text(tf, "stage/etc/systemd/system/r36ux-rgb.service", R36UX_RGB_SERVICE, mode=0o644)
        add_text(tf, "stage/etc/systemd/system/es-status-daemon.service", ES_STATUS_SERVICE, mode=0o644)
        add_text(tf, "stage/etc/systemd/system.conf.d/10-fastboot.conf", FASTBOOT_CONF, mode=0o644)
        add_text(tf, "stage/etc/openal/alsoft.conf", ALSOFT_CONF, mode=0o644)
        add_text(tf, "stage/home/.alsoftrc", ALSOFT_CONF, mode=0o644)
        add_text(tf, "stage/etc/timidity/timidity.cfg", TIMIDITY_CFG, mode=0o644)
        add_file(tf, ARKOS_REPO / "rootfs/dArkOS/etc/systemd/system/batteryplus.service", "stage/etc/systemd/system/batteryplus.service", mode=0o644)
        add_file(tf, ARKOS_REPO / "rootfs/dArkOS/etc/systemd/system/mali-select.service", "stage/etc/systemd/system/mali-select.service", mode=0o644)
        add_text(tf, "stage/etc/batteryplus/batteryplus.conf", batt_conf_txt, mode=0o644)
        add_text(tf, "stage/etc/sysctl.d/90-zram.conf", SYSCTL_ZRAM_CONF, mode=0o644)
        add_text(tf, "stage/etc/zram.conf", ZRAM_CONF, mode=0o644)
        count += 7

        # 5. udev rules (with 2048 KB read-ahead)
        add_text(tf, "stage/etc/udev/rules.d/60-sd-readahead.rules", ra_rules, mode=0o644)
        for rule in ("70-mali-dma-heap.rules", "99-mpp-service.rules", "99-odroidgo3.rules"):
            add_file(tf, ARKOS_REPO / f"rootfs/dArkOS/etc/udev/rules.d/{rule}", f"stage/etc/udev/rules.d/{rule}", mode=0o644)
            count += 1
        count += 1

        # 6. Quirks, ScummVM Beneath a Steel Sky entry & hardened clone.sh
        add_text(tf, "stage/quirks/ogage.happy5.conf", ogage_conf, mode=0o644)
        add_text(tf, "stage/quirks/asoundrc", asoundrc_txt, mode=0o644)
        add_text(tf, "stage/boot/clone.sh", patched_clone, mode=0o755)
        sc_ini = Path("G:/bios/scummvm.ini")
        if sc_ini.exists():
            sc_txt = sc_ini.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
            add_text(tf, "stage/quirks/scummvm_full.ini", sc_txt if sc_txt.endswith("\n") else sc_txt + "\n", mode=0o644)
            idx_sky = sc_txt.find("[sky]")
            if idx_sky >= 0:
                add_text(tf, "stage/quirks/scummvm_sky.ini", sc_txt[idx_sky:].strip() + "\n", mode=0o644)
                count += 1
        count += 7

        # 7. Crisp 1024x768 sharp-bilinear-simple RetroArch shaders
        shader_dir = Path(r"D:\r36s\r36_ultra_x_backup\shaders_src")
        add_file(tf, shader_dir / "sharp-bilinear-simple.glsl", "stage/shaders/shaders/sharp-bilinear-simple.glsl", mode=0o644)
        add_file(tf, shader_dir / "sharp-bilinear-simple.glslp", "stage/shaders/sharp-bilinear-simple.glslp", mode=0o644)
        count += 2

        # 8. Curated PPSSPP HD graphics profiles & 60 FPS cheats (from G:\psp\ppsspp\PSP)
        psp_root = Path("G:/psp/ppsspp/PSP")
        for ini in sorted((psp_root / "SYSTEM").glob("*.ini")):
            add_file(tf, ini, f"stage/ppsspp/SYSTEM/{ini.name}", mode=0o644)
            count += 1
        for ch in sorted((psp_root / "Cheats").glob("*.ini")):
            add_file(tf, ch, f"stage/ppsspp/Cheats/{ch.name}", mode=0o644)
            count += 1

        # 9. DLIIIV OS Native AArch64 Launcher, RGB Studio, Music & Cinema Player
        dl_dir = Path(r"D:\r36s\dliiiv_os")
        add_file(tf, dl_dir / "build/dliiiv-os", "stage/dliiiv/dliiiv-os", mode=0o755)
        add_file(tf, dl_dir / "build/dliiiv-rgb", "stage/dliiiv/dliiiv-rgb", mode=0o755)
        add_text(tf, "stage/dliiiv/launch_dliiiv.sh", DLIIIV_LAUNCH_SH, mode=0o755)
        add_text(tf, "stage/dliiiv/run_rom.sh", DLIIIV_RUN_ROM_SH, mode=0o755)
        add_text(tf, "stage/dliiiv/dliiiv_video.gptk", DLIIIV_VIDEO_GPTK, mode=0o644)
        for font_name in ("Inter-Regular.ttf", "Inter-SemiBold.ttf", "InterDisplay-Bold.ttf", "JetBrainsMono-SemiBold.ttf"):
            add_file(tf, dl_dir / f"assets/fonts/{font_name}", f"stage/dliiiv/assets/fonts/{font_name}", mode=0o644)
            count += 1
        add_text(tf, "stage/bin/mediaplayer.sh", MEDIAPLAYER_SH, mode=0o755)
        add_text(tf, "stage/lib/systemd/system-sleep/r36ux-rgb", RGB_SLEEP_HOOK, mode=0o755)
        add_text(tf, "stage/lib/systemd/system-shutdown/r36ux-rgb", RGB_SHUTDOWN_HOOK, mode=0o755)
        add_text(tf, "stage/tools/DLIIIV Music Studio.sh", DLIIIV_MEDIA_SH, mode=0o755)
        add_text(tf, "stage/tools/Switch to DLIIIV OS.sh", SWITCH_DLIIIV_SH, mode=0o755)
        count += 10

    print(f"Built {TAR_PATH} ({TAR_PATH.stat().st_size / 1048576:.2f} MB), {count} files.")


if __name__ == "__main__":
    main()
