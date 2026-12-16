# DLIIIV OS

**A native, 60 FPS AArch64 obsidian glassmorphic OS interface, dual-ring WS2812B RGB Studio, synced `.lrc` Music Player, and hardware-scaled Movie Theater for Rockchip RK3326 handhelds (built & tuned for the R36 Ultra X / `GRC802-MB V1.1` on dArkOS).**

---

## Features

- **Pure C / SDL2 KMSDRM (`1024×768` @ 60 FPS):** Loads the system's hardware-accelerated `libSDL2-2.0.so.0` dynamically (`dlopen`) and renders crisp **`VCR OSD Mono`** typography (with `JetBrains Mono` symbol fallback) via `stb_truetype`, radial ambient halos, and frosted glass cards with zero EmulationStation / Python UI lag.
- **Complete EmulationStation Replacement + Safe Fallback:** Hooks `emulationstation.service` cleanly via an instant early-boot systemd drop-in (`launch_dliiiv.sh`), suspends DRM master cleanly before launching emulators/ports, and preserves an instant toggle to Legacy EmulationStation in the **System Console**.
- **Native WS2812B Dual-Ring RGB Studio (`dliiiv-rgb`):**
  - Drives all `8` addressable LEDs (`4` Left + `4` Right) directly over `/dev/spidev1.0` (`8 MHz`, `GRB`, `0xFC`/`0xC0`) with `gpio2@ff260000` sysfs fallback.
  - **36 presets** (`18` solid colors + `18` dual-ring combos across 2 pages), **7 animation modes** (`Static`, `Breath`, `Dual Pulse`, `Orbital Chase`, `Rainbow`, `Synth Audio Reactive`, `Off`), independent `0–255` Left/Right mixers, and `5–100%` brightness control.
  - Global **`FN + L3`** preset cycle, **`FN + R3`** power toggle, and `systemd-sleep` / `systemd-shutdown` off/restore hooks.
- **Interactive Wi-Fi Scanner, Virtual Keyboard & 18-Setting System Console:** Built-in `nmcli` Wi-Fi network scanner & GamePad On-Screen Virtual Keyboard, SSH daemon toggle, NTP time sync, display backlight & ambient obsidian glow levels, clock `12h/24h` & startup screen picker, RK817 mute-safe `SPK/HP` routing, CPU governor / Mali 520MHz GPU lock, RetroArch 2D Sharp-Bilinear shader toggle, library rescan, and power controls.
- **Music & Synced `.lrc` Lyrics Stage:** Streams `.mp3`, `.flac`, `.ogg`, `.wav`, `.m4a`, `.opus` via `ffmpeg` PCM pipes into SDL audio with embedded album art extraction, **28-band spectrum bars**, Background Music mode, and smooth-scrolling `[mm:ss.xx]` `.lrc` lyrics.
- **Movie Theater:** Scans `/roms/movies/`, `/roms/videos/`, and `/roms/mplayer/`, auto-generates thumbnails, detects `.srt`/`.ass`/`.vtt` subtitles, and plays fullscreen `1024×768` gamepad-mapped video via `ffplay` + `gptokeyb`.
- **R36 Ultra X (`1024×768`, `1 GB RAM`, `4.4.189` / `Mali-G31 r13p0`) Tuning & Port Fixes:** Fixes OpenAL `dmix` `mmap = false`, PortMaster `R36UltraX` identity, Zelda ports (`zeldaolb`, `zelda3t`, `zelda_roth`, `zeldansq`, `Ship of Harkinian` `libzip.so.4` + 1GB RAM profile, `zeldadoi`), `libSDL2_gfx/image/mixer`/`libjpeg.so.8`/`libmpg123`/`libevdev`/`libbsd` AArch64 libs, `1024×768` GTA ports, and early parallel KMSDRM fast-boot.

---

## Controls Overview

| Input | Action |
|---|---|
| `L1` / `R1` | Switch OS Views (`Home`, `Library`, `Ports`, `RGB`, `Music`, `Cinema`, `System`) |
| `D-Pad` / `Left Stick` | Navigate grids, lists, and sliders |
| `A` | Select / Launch / Play-Pause / Save RGB |
| `B` | Back / Stop Music |
| `X` | Toggle Favorite / Grid-List View / Background Audio / Rescan |
| `Y` | Filter Favorites / Sync Left & Right RGB Rings / Shuffle |
| `L2` / `R2` | Fast-scroll library / Switch RGB Studio sub-tabs / Seek ±10s |
| `Select` / `Start` | Quick jump to RGB Studio / System Hub |
| `FN + L3` / `FN + R3` | Global hardware RGB cycle / Quick LEDs toggle |

---

## Building From Source (Zero External Cross-Sysroot Needed)

Uses [Zig `0.13.0`](https://ziglang.org/) to cross-compile for `aarch64-linux-gnu.2.31` from Windows or Linux:

```bash
# 1. Fetch stb headers and Inter / JetBrains Mono fonts
python3 scripts/fetch_deps.py

# 2. Cross-compile dliiiv-os & dliiiv-rgb for RK3326 AArch64
zig cc -target aarch64-linux-gnu.2.31 -O2 -Wall -Wextra -Werror -Isrc \
  -o build/dliiiv-os src/sdl_dyn.c src/rgb_hw.c src/sys_hw.c \
  src/library.c src/media_player.c src/ui_views.c src/main.c -ldl -lm -lpthread

zig cc -target aarch64-linux-gnu.2.31 -O2 -Wall -Wextra -Werror -Isrc \
  -o build/dliiiv-rgb src/rgb_hw.c src/dliiiv_rgb_main.c -lm
```

Or natively on an AArch64 target using `make`.

## Credits & Upstream Acknowledgments
- Built for **R36 Ultra X (`GRC802-MB V1.1`)** on top of [dArkOS](https://github.com/christianhaitian/darkos-updates) / [arkos4clone](https://github.com/lcdyk0517/arkos4clone) and [PortMaster](https://portmaster.games/).
- Single-header public domain libraries: [`stb_image.h`](https://github.com/nothings/stb) & [`stb_truetype.h`](https://github.com/nothings/stb).
- Typography: [Inter](https://rsms.me/inter/) and [JetBrains Mono](https://www.jetbrains.com/lp/mono/).
