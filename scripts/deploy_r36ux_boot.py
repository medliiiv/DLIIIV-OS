import shutil
from pathlib import Path

E_ROOT = Path("E:/")
ARKOS_REPO = Path(r"D:\r36s\r36_ultra_x_backup\arkos4clone_repo")
PAYLOAD_DIR = Path(r"D:\r36s\r36_ultra_x_backup\payload_out")
BOOT_BAK = Path(r"D:\r36s\r36_ultra_x_backup\old_256gb_boot_bak")

BOOT_INI = """odroidgoa-uboot-config

########################################################################
# R36 Ultra X (GRC802-MB V1.1) - dArkOS Optimized 1024x768 Boot Config
# Persistent template: boot.ini.default
########################################################################

# Boot Arguments: fastboot + silent TTY + 1.296GHz CPU / 520MHz GPU / 666MHz DMC
setenv bootargs "root=/dev/mmcblk0p2 rootwait rw fsck.repair=yes fastboot noresume rootdelay=0 mitigations=off net.ifnames=0 fbcon=rotate:0 quiet loglevel=0 vt.global_cursor_default=0 console=tty3 console=/dev/ttyFIQ0 consoleblank=0 max_cpufreq=1296 boot_cpufreq=1296 max_gpufreq=520 max_ddrfreq=666"

# Memory load addresses
setenv loadaddr "0x02000000"
setenv initrd_loadaddr "0x01100000"
setenv dtb_loadaddr "0x01f00000"

load mmc 1:1 ${loadaddr} Image
load mmc 1:1 ${initrd_loadaddr} uInitrd
load mmc 1:1 ${dtb_loadaddr} rk3326-r36ultrax-linux.dtb

booti ${loadaddr} ${initrd_loadaddr} ${dtb_loadaddr}
"""

AUTORUN_SH = r"""#!/bin/sh
# R36 Ultra X (GRC802-MB V1.1) - Ultra-Fast Boot, RGB, Wi-Fi & 1GB/768p Optimization
ROOT="$1"
BOOT="$2"
LOG="${BOOT}/autorun_log.txt"
READY_FLAG="${ROOT}/etc/.darkos_r36ux_ready_v5"

# =============================================================
# 0. IMMEDIATE HARDWARE PERFORMANCE BOOST (<0.05s Every Boot)
# =============================================================
for cpu in /sys/devices/system/cpu/cpu*/cpufreq; do
    echo performance > "${cpu}/scaling_governor" 2>/dev/null || echo ondemand > "${cpu}/scaling_governor" 2>/dev/null || true
    echo 1296000 > "${cpu}/scaling_max_freq" 2>/dev/null || true
    echo 1296000 > "${cpu}/scaling_min_freq" 2>/dev/null || true
done

for gdev in /sys/class/devfreq/*gpu*; do
    echo performance > "${gdev}/governor" 2>/dev/null || true
    echo 520000000 > "${gdev}/max_freq" 2>/dev/null || true
    echo 520000000 > "${gdev}/min_freq" 2>/dev/null || true
done
[ -f /sys/kernel/debug/clk/clk_gpu/clk_rate ] && echo 520000000 > /sys/kernel/debug/clk/clk_gpu/clk_rate 2>/dev/null || true

for dmc in /sys/class/devfreq/*dmc*; do
    echo performance > "${dmc}/governor" 2>/dev/null || true
done

for ra in /sys/block/mmcblk*/queue/read_ahead_kb; do
    echo 2048 > "$ra" 2>/dev/null || true
done
for q in /sys/block/mmcblk*/queue/scheduler; do
    echo deadline > "$q" 2>/dev/null || echo mq-deadline > "$q" 2>/dev/null || true
done

# Auto-repair exFAT partition only if unmounted & dirty
if [ -b /dev/mmcblk0p3 ] && ! grep -q '/dev/mmcblk0p3 ' /proc/mounts 2>/dev/null && command -v fsck.exfat >/dev/null 2>&1; then
    fsck.exfat -a /dev/mmcblk0p3 >/dev/null 2>&1 || true
fi

# =============================================================
# FAST-PATH EXIT (After one-time Ultra X setup completes)
# =============================================================
pick_zram_algo() {
    avail=" $(tr -d '[]' < /sys/block/zram0/comp_algorithm 2>/dev/null) "
    for a in zstd lz4 lzo-rle lzo; do
        case "$avail" in *" $a "*) echo "$a"; return 0 ;; esac
    done
}

if [ -f "$READY_FLAG" ] && [ ! -f "${BOOT}/force_update" ]; then
    echo 0 > /proc/sys/vm/page-cluster 2>/dev/null || true
    echo 100 > /proc/sys/vm/swappiness 2>/dev/null || true
    echo 50 > /proc/sys/vm/vfs_cache_pressure 2>/dev/null || true
    if [ -f /sys/block/zram0/disksize ] && ! grep -q zram0 /proc/swaps 2>/dev/null; then
        algo=$(pick_zram_algo)
        [ -n "$algo" ] && echo "$algo" > /sys/block/zram0/comp_algorithm 2>/dev/null || true
        echo 1073741824 > /sys/block/zram0/disksize 2>/dev/null || true
        mkswap /dev/zram0 2>/dev/null && swapon -p 100 /dev/zram0 2>/dev/null || true
    fi
    exit 0
fi

echo "=== R36 Ultra X Setup Started at $(date) ===" > "$LOG"
echo "Root: $ROOT, Boot: $BOOT" >> "$LOG"

# =============================================================
# 1. EXTRACT r36ux_payload.tar.gz TO STAGING
# =============================================================
STAGE="${ROOT}/tmp/r36ux_stage/stage"
rm -rf "${ROOT}/tmp/r36ux_stage" 2>/dev/null || true
mkdir -p "${ROOT}/tmp/r36ux_stage" 2>/dev/null || true

if [ -f "${BOOT}/r36ux_payload.tar.gz" ]; then
    if tar -xzf "${BOOT}/r36ux_payload.tar.gz" -C "${ROOT}/tmp/r36ux_stage" --no-same-owner 2>> "$LOG"; then
        echo "  Extracted r36ux_payload.tar.gz OK" >> "$LOG"
    else
        echo "  [ERR] Failed to extract r36ux_payload.tar.gz" >> "$LOG"
    fi
else
    echo "  [ERR] Missing ${BOOT}/r36ux_payload.tar.gz" >> "$LOG"
fi

if [ -d "$STAGE" ]; then
    # A. Kernel 4.4.189 modules (honoring usrmerge symlinks safely)
    mkdir -p "${ROOT}/usr/lib/modules" "${ROOT}/usr/lib/firmware" 2>/dev/null || true
    if [ -d "${STAGE}/modules/4.4.189" ]; then
        rm -rf "${ROOT}/usr/lib/modules/4.4.189" 2>/dev/null || true
        cp -rf "${STAGE}/modules/4.4.189" "${ROOT}/usr/lib/modules/" 2>> "$LOG" || true
        if [ ! -L "${ROOT}/lib" ] && [ ! -L "${ROOT}/lib/modules" ]; then
            mkdir -p "${ROOT}/lib/modules" 2>/dev/null || true
            rm -rf "${ROOT}/lib/modules/4.4.189" 2>/dev/null || true
            ln -sfn /usr/lib/modules/4.4.189 "${ROOT}/lib/modules/4.4.189" 2>/dev/null || true
        fi
        echo "  Installed kernel modules 4.4.189 + rk915.ko" >> "$LOG"
    fi

    # B. rk915 Wi-Fi firmware
    if [ -d "${STAGE}/firmware" ]; then
        cp -f "${STAGE}/firmware/"* "${ROOT}/usr/lib/firmware/" 2>> "$LOG" || true
        if [ ! -L "${ROOT}/lib" ] && [ ! -L "${ROOT}/lib/firmware" ]; then
            mkdir -p "${ROOT}/lib/firmware" 2>/dev/null || true
            cp -f "${STAGE}/firmware/"* "${ROOT}/lib/firmware/" 2>> "$LOG" || true
        fi
        echo "  Installed rk915_fw.bin & rk915_patch.bin" >> "$LOG"
    fi

    # C. System binaries, sbin, RGB suite, es-status, zram, udev, systemd, sysctl, batteryplus
    mkdir -p "${ROOT}/usr/local/bin" "${ROOT}/usr/local/sbin" "${ROOT}/etc/modules-load.d" "${ROOT}/etc/udev/rules.d" "${ROOT}/etc/systemd/system" "${ROOT}/etc/batteryplus" "${ROOT}/etc/sysctl.d" 2>/dev/null || true
    cp -f "${STAGE}/bin/"* "${ROOT}/usr/local/bin/" 2>> "$LOG" || true
    chmod 755 "${ROOT}/usr/local/bin/console_detect" "${ROOT}/usr/local/bin/ogage" "${ROOT}/usr/local/bin/batteryplus" "${ROOT}/usr/local/bin/ws2812" "${ROOT}/usr/local/bin/r36ux_ws2812.py" "${ROOT}/usr/local/bin/r36ux_rgb.sh" "${ROOT}/usr/local/bin/r36ux_rgb_hotkey.py" "${ROOT}/usr/local/bin/es-status-daemon.sh" "${ROOT}/usr/local/bin/zram-setup.sh" "${ROOT}/usr/local/bin/mediaplayer.sh" 2>/dev/null || true
    cp -f "${STAGE}/sbin/"* "${ROOT}/usr/local/sbin/" 2>> "$LOG" || true
    chmod 755 "${ROOT}/usr/local/sbin/mali-select" 2>/dev/null || true

    # C2. DLIIIV OS Native AArch64 Launcher, RGB Studio & System Sleep/Shutdown Hooks
    if [ -d "${STAGE}/dliiiv" ]; then
        mkdir -p "${ROOT}/opt/dliiiv/assets/fonts" 2>/dev/null || true
        cp -rf "${STAGE}/dliiiv/"* "${ROOT}/opt/dliiiv/" 2>> "$LOG" || true
        chmod 755 "${ROOT}/opt/dliiiv/dliiiv-os" "${ROOT}/opt/dliiiv/dliiiv-rgb" "${ROOT}/opt/dliiiv/launch_dliiiv.sh" "${ROOT}/opt/dliiiv/run_rom.sh" 2>/dev/null || true
        chmod 644 "${ROOT}/opt/dliiiv/dliiiv_video.gptk" "${ROOT}/opt/dliiiv/assets/fonts/"*.ttf 2>/dev/null || true
        chown -R ark:ark "${ROOT}/opt/dliiiv" 2>/dev/null || true
        echo "  Installed DLIIIV OS + RGB Studio into /opt/dliiiv" >> "$LOG"
    fi
    if [ -f "${STAGE}/lib/systemd/system-sleep/r36ux-rgb" ]; then
        mkdir -p "${ROOT}/lib/systemd/system-sleep" "${ROOT}/lib/systemd/system-shutdown" 2>/dev/null || true
        cp -f "${STAGE}/lib/systemd/system-sleep/r36ux-rgb" "${ROOT}/lib/systemd/system-sleep/r36ux-rgb" 2>/dev/null || true
        cp -f "${STAGE}/lib/systemd/system-shutdown/r36ux-rgb" "${ROOT}/lib/systemd/system-shutdown/r36ux-rgb" 2>/dev/null || true
        chmod 755 "${ROOT}/lib/systemd/system-sleep/r36ux-rgb" "${ROOT}/lib/systemd/system-shutdown/r36ux-rgb" 2>/dev/null || true
    fi

    cp -f "${STAGE}/etc/modules-load.d/"* "${ROOT}/etc/modules-load.d/" 2>/dev/null || true
    cp -f "${STAGE}/etc/udev/rules.d/"* "${ROOT}/etc/udev/rules.d/" 2>/dev/null || true
    cp -f "${STAGE}/etc/systemd/system/"* "${ROOT}/etc/systemd/system/" 2>/dev/null || true
    if [ -f "${STAGE}/etc/systemd/system.conf.d/10-fastboot.conf" ]; then
        mkdir -p "${ROOT}/etc/systemd/system.conf.d" 2>/dev/null || true
        cp -f "${STAGE}/etc/systemd/system.conf.d/10-fastboot.conf" "${ROOT}/etc/systemd/system.conf.d/10-fastboot.conf" 2>/dev/null || true
    fi
    if [ -f "${STAGE}/etc/openal/alsoft.conf" ]; then
        mkdir -p "${ROOT}/etc/openal" 2>/dev/null || true
        cp -f "${STAGE}/etc/openal/alsoft.conf" "${ROOT}/etc/openal/alsoft.conf" 2>/dev/null || true
        cp -f "${STAGE}/etc/openal/alsoft.conf" "${ROOT}/home/ark/.alsoftrc" 2>/dev/null || true
    fi
    if [ -f "${STAGE}/etc/timidity/timidity.cfg" ]; then
        mkdir -p "${ROOT}/etc/timidity" 2>/dev/null || true
        cp -f "${STAGE}/etc/timidity/timidity.cfg" "${ROOT}/etc/timidity/timidity.cfg" 2>/dev/null || true
    fi
    mkdir -p "${ROOT}/usr/share/sounds/sf2" 2>/dev/null || true
    ln -sf /roms/bios/TimGM6mb.sf2 "${ROOT}/usr/share/sounds/sf2/TimGM6mb.sf2" 2>/dev/null || true
    ln -sf /roms/bios/TimGM6mb.sf2 "${ROOT}/usr/share/sounds/sf2/FluidR3_GM.sf2" 2>/dev/null || true
    ln -sf /roms/bios/TimGM6mb.sf2 "${ROOT}/usr/share/sounds/sf2/default.sf2" 2>/dev/null || true
    ln -sf /roms/bios/scummvm/extra/Roland_SC-55.sf2 "${ROOT}/usr/share/sounds/sf2/GeneralUser_GS.sf2" 2>/dev/null || true
    ln -sf /roms/bios/scummvm/extra/Roland_SC-55.sf2 "${ROOT}/usr/share/sounds/sf2/Roland_SC-55.sf2" 2>/dev/null || true
    cp -f "${STAGE}/etc/batteryplus/batteryplus.conf" "${ROOT}/etc/batteryplus/batteryplus.conf" 2>/dev/null || true
    cp -f "${STAGE}/etc/sysctl.d/90-zram.conf" "${ROOT}/etc/sysctl.d/90-zram.conf" 2>/dev/null || true
    cp -f "${STAGE}/etc/zram.conf" "${ROOT}/etc/zram.conf" 2>/dev/null || true

    # D. Quirk, audio dmix & ogage config (FN = BTN_TRIGGER_HAPPY5 / index 16)
    mkdir -p "${ROOT}/home/ark/.quirks" 2>/dev/null || true
    if [ -f "${STAGE}/quirks/ogage.happy5.conf" ]; then
        cp -f "${STAGE}/quirks/ogage.happy5.conf" "${ROOT}/home/ark/.quirks/ogage.happy5.conf" 2>/dev/null || true
        cp -f "${STAGE}/quirks/ogage.happy5.conf" "${ROOT}/home/ark/ogage.conf" 2>/dev/null || true
        cp -f "${STAGE}/quirks/ogage.happy5.conf" "${ROOT}/etc/ogage.conf" 2>/dev/null || true
    fi
    if [ -f "${STAGE}/quirks/asoundrc" ]; then
        cp -f "${STAGE}/quirks/asoundrc" "${ROOT}/home/ark/.quirks/asoundrc" 2>/dev/null || true
        cp -f "${STAGE}/quirks/asoundrc" "${ROOT}/home/ark/.asoundrc" 2>/dev/null || true
    fi
    if [ -f "${STAGE}/quirks/scummvm_sky.ini" ]; then
        mkdir -p "${ROOT}/home/ark/.config/scummvm" 2>/dev/null || true
        sc_dst="${ROOT}/home/ark/.config/scummvm/scummvm.ini"
        touch "$sc_dst" 2>/dev/null || true
        sed -i '/^soundfont=/d;/^gm_device=/d;/^mt32_device=/d;/^enable_gs=/d;/^multi_midi=/d;/^aspect_ratio=/d;/^filtering=/d;/^last_fullscreen_mode_width=/d;/^last_fullscreen_mode_height=/d' "$sc_dst" 2>/dev/null || true
        if grep -q '^\[scummvm\]' "$sc_dst" 2>/dev/null; then
            sed -i '/^\[scummvm\]/a soundfont=/home/ark/.config/retroarch/system/scummvm/extra/Roland_SC-55.sf2\ngm_device=fluidsynth\nmt32_device=fluidsynth\nenable_gs=true\nmulti_midi=true\naspect_ratio=true\nfiltering=false\nlast_fullscreen_mode_width=1024\nlast_fullscreen_mode_height=768' "$sc_dst" 2>/dev/null || true
        elif [ -f "${STAGE}/quirks/scummvm_full.ini" ]; then
            cp -f "${STAGE}/quirks/scummvm_full.ini" "$sc_dst" 2>/dev/null || true
            sed -i 's|^themepath=.*|themepath=/opt/scummvm/themes|;s|^extrapath=.*|extrapath=/opt/scummvm/extra|' "$sc_dst" 2>/dev/null || true
        fi
        if ! grep -q '^\[sky\]' "$sc_dst" 2>/dev/null; then
            printf '\n' >> "$sc_dst"
            cat "${STAGE}/quirks/scummvm_sky.ini" >> "$sc_dst"
            echo "  Added ScummVM games & SoundFont config" >> "$LOG"
        elif ! grep -q '^\[queen\]' "$sc_dst" 2>/dev/null && [ -f "${STAGE}/quirks/scummvm_full.ini" ]; then
            sed -n '/^\[queen\]/,$p' "${STAGE}/quirks/scummvm_full.ini" >> "$sc_dst" 2>/dev/null || true
            echo "  Synced ScummVM freeware classics [queen/lure/drascula]" >> "$LOG"
        fi
    fi

    # E. Patched clone.sh & Options/Tools RGB menu
    if [ -f "${STAGE}/boot/clone.sh" ]; then
        cp -f "${STAGE}/boot/clone.sh" "${BOOT}/clone.sh" 2>/dev/null || true
        cp -f "${STAGE}/boot/clone.sh" "${ROOT}/usr/local/bin/clone.sh" 2>/dev/null || true
        chmod 755 "${ROOT}/usr/local/bin/clone.sh" 2>/dev/null || true
    fi
    if [ -d "${STAGE}/tools" ]; then
        for tdir in "${ROOT}/opt/system" "${ROOT}/opt/system/Tools" "${ROOT}/opt/cmds"; do
            mkdir -p "$tdir" 2>/dev/null || true
            cp -f "${STAGE}/tools/"*.sh "$tdir/" 2>/dev/null || true
            chmod 755 "$tdir/"*.sh 2>/dev/null || true
            rm -f "${tdir}/gamelist.xml" 2>/dev/null || true
        done
        chown -R ark:ark "${ROOT}/opt/system" "${ROOT}/opt/cmds" 2>/dev/null || true
    fi

    # F. Crisp 1024x768 RetroArch shaders (2D sharp-bilinear-simple) & PPSSPP HD configs
    if [ -d "${STAGE}/shaders" ]; then
        for ra_base in "${ROOT}/home/ark/.config/retroarch" "${ROOT}/home/ark/.config/retroarch32"; do
            if [ -d "$ra_base" ]; then
                mkdir -p "${ra_base}/shaders/shaders" 2>/dev/null || true
                cp -f "${STAGE}/shaders/sharp-bilinear-simple.glslp" "${ra_base}/shaders/" 2>/dev/null || true
                cp -f "${STAGE}/shaders/shaders/sharp-bilinear-simple.glsl" "${ra_base}/shaders/shaders/" 2>/dev/null || true
            fi
        done
        echo "  Installed sharp-bilinear-simple shader into RetroArch & RetroArch32" >> "$LOG"
    fi
    if [ -d "${STAGE}/ppsspp" ]; then
        for psp_dst in "${ROOT}/home/ark/.config/ppsspp/PSP" "${ROOT}/opt/ppsspp/backupforromsfolder/ppsspp/PSP"; do
            mkdir -p "${psp_dst}/SYSTEM" "${psp_dst}/Cheats" 2>/dev/null || true
            cp -f "${STAGE}/ppsspp/SYSTEM/"*.ini "${psp_dst}/SYSTEM/" 2>/dev/null || true
            cp -f "${STAGE}/ppsspp/Cheats/"*.ini "${psp_dst}/Cheats/" 2>/dev/null || true
        done
        echo "  Synced tuned PPSSPP HD configs & 60 FPS cheats" >> "$LOG"
    fi

    # Default Cyan RGB preset if none saved yet
    [ -f "${ROOT}/etc/r36ux_rgb_mode" ] || printf 'cyan\n' > "${ROOT}/etc/r36ux_rgb_mode" 2>/dev/null || true
fi

rm -rf "${ROOT}/tmp/r36ux_stage" 2>/dev/null || true
printf 'r36ultrax\n' > "${BOOT}/.console" 2>/dev/null || true

# =============================================================
# 2. DISABLE LEGACY R36S SERVICES & ENABLE ULTRA X SERVICES
# =============================================================
echo "--- Updating Systemd Units & Wi-Fi (rk915) ---" >> "$LOG"
mkdir -p "${ROOT}/etc/systemd/system/multi-user.target.wants" "${ROOT}/etc/systemd/system/sysinit.target.wants" 2>/dev/null || true

# Mask legacy r36-config.service so it never overrides ogage/640x480
rm -f "${ROOT}/etc/systemd/system/multi-user.target.wants/r36-config.service" 2>/dev/null || true
ln -sf /dev/null "${ROOT}/etc/systemd/system/r36-config.service" 2>/dev/null || true

# Enable Ultra X RGB controller, batteryplus, es-status-daemon, ogage, perf, mali-select
ln -sf /etc/systemd/system/r36ux-rgb.service "${ROOT}/etc/systemd/system/multi-user.target.wants/r36ux-rgb.service" 2>/dev/null || true
ln -sf /etc/systemd/system/batteryplus.service "${ROOT}/etc/systemd/system/multi-user.target.wants/batteryplus.service" 2>/dev/null || true
ln -sf /etc/systemd/system/es-status-daemon.service "${ROOT}/etc/systemd/system/multi-user.target.wants/es-status-daemon.service" 2>/dev/null || true
ln -sf /etc/systemd/system/mali-select.service "${ROOT}/etc/systemd/system/sysinit.target.wants/mali-select.service" 2>/dev/null || true
if [ -f "${ROOT}/etc/systemd/system/ogage.service" ]; then
    ln -sf /etc/systemd/system/ogage.service "${ROOT}/etc/systemd/system/multi-user.target.wants/ogage.service" 2>/dev/null || true
elif [ -f "${ROOT}/lib/systemd/system/ogage.service" ]; then
    ln -sf /lib/systemd/system/ogage.service "${ROOT}/etc/systemd/system/multi-user.target.wants/ogage.service" 2>/dev/null || true
fi

# Unmask built-in Wi-Fi & time sync while keeping wait-online masked for instant boot
for wsvc in wpa_supplicant.service networking.service NetworkManager.service systemd-timesyncd.service; do
    if [ -L "${ROOT}/etc/systemd/system/${wsvc}" ]; then
        rm -f "${ROOT}/etc/systemd/system/${wsvc}" 2>/dev/null || true
    fi
    if [ -f "${ROOT}/lib/systemd/system/${wsvc}" ]; then
        ln -sf "/lib/systemd/system/${wsvc}" "${ROOT}/etc/systemd/system/multi-user.target.wants/${wsvc}" 2>/dev/null || true
    fi
done

for masksvc in \
    systemd-udev-settle.service \
    systemd-networkd-wait-online.service \
    NetworkManager-wait-online.service \
    ModemManager.service \
    bluetooth.service \
    cups.service \
    cups-browsed.service \
    avahi-daemon.service \
    plymouth-start.service \
    plymouth-read-write.service \
    plymouth-quit.service \
    plymouth-quit-wait.service \
    plymouth-halt.service \
    plymouth-reboot.service \
    e2scrub_all.timer \
    e2scrub_reap.service \
    fstrim.timer \
    keyboard-setup.service \
    console-setup.service \
    setvtrgb.service \
    systemd-journal-flush.service \
    apt-daily.service apt-daily.timer \
    apt-daily-upgrade.service apt-daily-upgrade.timer \
    man-db.service man-db.timer; do
    ln -sf /dev/null "${ROOT}/etc/systemd/system/${masksvc}" 2>/dev/null || true
    rm -f "${ROOT}/etc/systemd/system/multi-user.target.wants/${masksvc}" 2>/dev/null || true
    rm -f "${ROOT}/etc/systemd/system/sysinit.target.wants/${masksvc}" 2>/dev/null || true
done

if [ -f "${ROOT}/etc/default/networking" ]; then
    sed -i '/^WAIT_ONLINE_TIMEOUT=/d' "${ROOT}/etc/default/networking" 2>/dev/null || true
    echo "WAIT_ONLINE_TIMEOUT=0" >> "${ROOT}/etc/default/networking"
fi

# =============================================================
# 3. 1GB RAM VM, ZRAM (1024MB), SPEAKER-SAFE AUDIO & PERF SERVICE
# =============================================================
echo "--- Configuring 1GB RAM + 1024MB zRAM + Safe RK817 Audio ---" >> "$LOG"
echo 0 > /proc/sys/vm/page-cluster 2>/dev/null || true
echo 100 > /proc/sys/vm/swappiness 2>/dev/null || true
echo 50 > /proc/sys/vm/vfs_cache_pressure 2>/dev/null || true
if [ -f /sys/block/zram0/disksize ] && ! grep -q zram0 /proc/swaps 2>/dev/null; then
    algo=$(pick_zram_algo)
    [ -n "$algo" ] && echo "$algo" > /sys/block/zram0/comp_algorithm 2>/dev/null || true
    echo 1073741824 > /sys/block/zram0/disksize 2>/dev/null || true
    mkswap /dev/zram0 2>/dev/null && swapon -p 100 /dev/zram0 2>/dev/null || true
fi

# Disable any slow SD swapfile entry in fstab
if [ -f "${ROOT}/etc/fstab" ]; then
    sed -i '/swapfile/s/^[^#]/# &/' "${ROOT}/etc/fstab" 2>/dev/null || true
fi

cat > "${ROOT}/usr/local/bin/r36s_perf_apply.sh" << 'PERF_RUN'
#!/bin/sh
for cpu in /sys/devices/system/cpu/cpu*/cpufreq; do
    echo performance > "${cpu}/scaling_governor" 2>/dev/null || echo ondemand > "${cpu}/scaling_governor" 2>/dev/null || true
    echo 1296000 > "${cpu}/scaling_max_freq" 2>/dev/null || true
    echo 1296000 > "${cpu}/scaling_min_freq" 2>/dev/null || true
done
for gf in /sys/class/devfreq/*gpu*; do
    echo performance > "${gf}/governor" 2>/dev/null || true
    echo 520000000 > "${gf}/max_freq" 2>/dev/null || true
    echo 520000000 > "${gf}/min_freq" 2>/dev/null || true
done
for dmc in /sys/class/devfreq/*dmc*; do
    echo performance > "${dmc}/governor" 2>/dev/null || true
done
for ra in /sys/block/mmcblk*/queue/read_ahead_kb; do
    echo 2048 > "$ra" 2>/dev/null || true
done
for q in /sys/block/mmcblk*/queue/scheduler; do
    echo deadline > "$q" 2>/dev/null || echo mq-deadline > "$q" 2>/dev/null || true
done

# Auto-repair exFAT partition only if unmounted & dirty
if [ -b /dev/mmcblk0p3 ] && ! grep -q '/dev/mmcblk0p3 ' /proc/mounts 2>/dev/null && command -v fsck.exfat >/dev/null 2>&1; then
    fsck.exfat -a /dev/mmcblk0p3 >/dev/null 2>&1 || true
fi
if [ -f /sys/block/zram0/disksize ] && ! grep -q zram0 /proc/swaps 2>/dev/null; then
    echo 1 > /sys/block/zram0/reset 2>/dev/null || true
    avail=" $(tr -d '[]' < /sys/block/zram0/comp_algorithm 2>/dev/null) "
    algo=""
    for a in zstd lz4 lzo-rle lzo; do
        case "$avail" in *" $a "*) algo="$a"; break ;; esac
    done
    [ -n "$algo" ] && echo "$algo" > /sys/block/zram0/comp_algorithm 2>/dev/null || true
    echo 1073741824 > /sys/block/zram0/disksize 2>/dev/null || true
    mkswap /dev/zram0 >/dev/null 2>&1 && swapon -p 100 /dev/zram0 >/dev/null 2>&1 || true
fi
# 1GB LPDDR3 + pure zRAM VM profile: zero cluster prefetch, swappiness=100, hot SD ROM cache
echo 0 > /proc/sys/vm/page-cluster 2>/dev/null || true
echo 100 > /proc/sys/vm/swappiness 2>/dev/null || true
echo 50 > /proc/sys/vm/vfs_cache_pressure 2>/dev/null || true
echo 20 > /proc/sys/vm/dirty_ratio 2>/dev/null || true
echo 10 > /proc/sys/vm/dirty_background_ratio 2>/dev/null || true

# Speaker-safe RK817 audio route (Issue #398 protection: mute BEFORE path switch, never force 100%)
pb_path=$(amixer get 'Playback Path' 2>/dev/null | sed -n "s/.*Item0: '\([^']*\)'.*/\1/p")
if [ "$pb_path" = "OFF" ] || [ "$pb_path" = "HP" ] || [ -z "$pb_path" ]; then
    cur_vol=$(amixer get 'Playback' 2>/dev/null | sed -n 's/.*Front Left: \([0-9]*\).*/\1/p')
    amixer -q sset 'Playback' 0 >/dev/null 2>&1 || true
    amixer -q sset 'Playback Path' 'SPK' >/dev/null 2>&1 || true
    sleep 0.2
    if [ -n "$cur_vol" ] && [ "$cur_vol" -gt 0 ] 2>/dev/null; then
        amixer -q sset 'Playback' "$cur_vol" >/dev/null 2>&1 || true
    else
        amixer -q sset 'Playback' 78% unmute >/dev/null 2>&1 || true
    fi
fi
PERF_RUN
chmod 755 "${ROOT}/usr/local/bin/r36s_perf_apply.sh" 2>/dev/null || true

cat > "${ROOT}/etc/systemd/system/r36s-perf.service" << 'PERF_SVC'
[Unit]
Description=R36 Ultra X Hardware Performance, zRAM & Audio Route
DefaultDependencies=no
After=local-fs.target sound.target

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/local/bin/r36s_perf_apply.sh

[Install]
WantedBy=multi-user.target
PERF_SVC
ln -sf /etc/systemd/system/r36s-perf.service "${ROOT}/etc/systemd/system/multi-user.target.wants/r36s-perf.service" 2>/dev/null || true

# =============================================================
# 4. HOSTNAME, EMULATIONSTATION (220MB VRAM, WIFI ICON) & RETROARCH 768P
# =============================================================
echo "--- Tuning EmulationStation (MaxVRAM=220) & RetroArch (Native 768p) ---" >> "$LOG"
printf 'r36ultrax\n' > "${ROOT}/etc/hostname" 2>/dev/null || true
if [ -f "${ROOT}/etc/hosts" ]; then
    sed -i '/127\.0\.1\.1/d' "${ROOT}/etc/hosts" 2>/dev/null || true
    printf '127.0.1.1\tr36ultrax\n' >> "${ROOT}/etc/hosts" 2>/dev/null || true
fi

# Refresh ES theme symlink & clear cached internal gamelists
mkdir -p "${ROOT}/home/ark/.emulationstation" "${ROOT}/etc/emulationstation" 2>/dev/null || true
rm -rf "${ROOT}/home/ark/.emulationstation/themes" "${ROOT}/etc/emulationstation/themes" 2>/dev/null || true
ln -sf /roms/themes "${ROOT}/home/ark/.emulationstation/themes" 2>/dev/null || true
ln -sf /roms/themes "${ROOT}/etc/emulationstation/themes" 2>/dev/null || true
rm -rf "${ROOT}/home/ark/.emulationstation/gamelists" 2>/dev/null || true

# Issue #486 fix: avoid ffplay GIF/VID teardown black-screen exit loop by using static PIC mode
# Fix PortMaster device identity so R36UltraX is NEVER misdetected as 640x480 G350
mkdir -p "${ROOT}/home/ark/.config" 2>/dev/null || true
rm -f "${ROOT}/home/ark/.config/.GameLoadingIMode"* "${ROOT}/home/ark/.config/.LOADING_IMAGE_"* 2>/dev/null || true
touch "${ROOT}/home/ark/.config/.GameLoadingIModePIC" 2>/dev/null || true
printf 'R36UltraX\n' > "${ROOT}/home/ark/.config/.CUSTOM_DEVICE" 2>/dev/null || true
printf 'R36UltraX\n' > "${ROOT}/home/ark/.config/.DEVICE" 2>/dev/null || true
printf 'R36UltraX\n' > "${ROOT}/etc/device_model" 2>/dev/null || true
grep -q '^ALSOFT_DRIVERS=' "${ROOT}/etc/environment" 2>/dev/null || printf 'ALSOFT_DRIVERS=alsa\n' >> "${ROOT}/etc/environment" 2>/dev/null || true

# Boot directly into DLIIIV OS via emulationstation.service systemd drop-in (preserving original ES safely)
es_orig_exec=""
for ufile in "${ROOT}/etc/systemd/system/emulationstation.service" "${ROOT}/lib/systemd/system/emulationstation.service"; do
    if [ -f "$ufile" ]; then
        cand=$(grep -m1 '^ExecStart=' "$ufile" | sed 's/^ExecStart=//')
        [ -n "$cand" ] && [ "$cand" != "/opt/dliiiv/launch_dliiiv.sh" ] && { es_orig_exec="$cand"; break; }
    fi
done
if [ -n "$es_orig_exec" ]; then
    printf '#!/bin/sh\nexec %s "$@"\n' "$es_orig_exec" > "${ROOT}/opt/dliiiv/es_orig.sh" 2>/dev/null || true
    chmod 755 "${ROOT}/opt/dliiiv/es_orig.sh" 2>/dev/null || true
fi
mkdir -p "${ROOT}/etc/systemd/system/emulationstation.service.d" 2>/dev/null || true
cat > "${ROOT}/etc/systemd/system/emulationstation.service.d/dliiiv.conf" << 'ES_DROPIN'
[Service]
ExecStart=
ExecStart=/opt/dliiiv/launch_dliiiv.sh
ES_DROPIN
rm -f "${ROOT}/opt/dliiiv/.use_emulationstation" 2>/dev/null || true
echo "  Configured emulationstation.service.d/dliiiv.conf (orig=$es_orig_exec)" >> "$LOG"

for es_cfg in \
    "${ROOT}/home/ark/.emulationstation/es_settings.cfg" \
    "${ROOT}/etc/emulationstation/es_settings.cfg"; do
    if [ -f "$es_cfg" ]; then
        sed -i '/name="Language"/d;/name="ParseGamelistOnly"/d;/name="MaxVRAM"/d;/name="OptimizeVRAM"/d;/name="ThreadedLoading"/d;/name="TransitionStyle"/d;/name="GamelistViewStyle"/d;/name="ThemeSet"/d;/name="GameLoadingIMode"/d;/name="GameLoadingImage"/d;/name="n64\.emulator"/d;/name="n64\.core"/d;/name="networkIcon"/d' "$es_cfg" 2>/dev/null || true
        sed -i 's|</config>|  <string name="Language" value="en_US" />\n  <bool name="ParseGamelistOnly" value="true" />\n  <int name="MaxVRAM" value="220" />\n  <bool name="OptimizeVRAM" value="true" />\n  <bool name="ThreadedLoading" value="true" />\n  <string name="TransitionStyle" value="instant" />\n  <string name="GamelistViewStyle" value="detailed" />\n  <string name="ThemeSet" value="es-theme-retrodark" />\n  <string name="GameLoadingIMode" value="pic" />\n  <string name="GameLoadingImage" value="default" />\n  <string name="n64.emulator" value="standalone-Rice" />\n  <string name="n64.core" value="" />\n  <bool name="networkIcon" value="true" />\n</config>|' "$es_cfg" 2>/dev/null || true
    fi
done

for racfg in \
    "${ROOT}/home/ark/.config/retroarch/retroarch.cfg" \
    "${ROOT}/home/ark/.config/retroarch32/retroarch.cfg" \
    "${ROOT}/etc/retroarch.cfg" \
    "${ROOT}/home/ark/.quirks/retroarch64.cfg" \
    "${ROOT}/home/ark/.quirks/retroarch32.cfg"; do
    if [ -f "$racfg" ]; then
        sed -i '/^video_fullscreen_x/d;/^video_fullscreen_y/d;/^video_threaded/d;/^video_vsync/d;/^video_hard_sync/d;/^video_smooth/d;/^video_shader_enable/d;/^video_shader =/d;/^menu_linear_filter/d;/^rewind_enable/d;/^run_ahead_enabled/d;/^audio_driver/d;/^audio_out_rate/d;/^audio_volume/d;/^audio_latency/d;/^audio_resampler_quality/d;/^input_enable_hotkey_btn/d' "$racfg" 2>/dev/null || true
        cat >> "$racfg" << 'RA_TUNE'
video_fullscreen_x = "0"
video_fullscreen_y = "0"
video_threaded = "true"
video_vsync = "true"
video_hard_sync = "false"
video_smooth = "false"
video_shader_enable = "true"
menu_linear_filter = "false"
rewind_enable = "false"
run_ahead_enabled = "false"
audio_driver = "alsa"
audio_out_rate = "44100"
audio_volume = "0.000000"
audio_latency = "64"
audio_resampler_quality = "3"
input_enable_hotkey_btn = "16"
RA_TUNE
    fi
done

# Per-core RetroArch 2D sharp-bilinear presets vs 3D smooth presets + core graphics options
set_ra_opt() {
    local file="$1" key="$2" val="$3"
    sed -i "/^${key}[[:space:]]*=/d" "$file" 2>/dev/null || true
    printf '%s = "%s"\n' "$key" "$val" >> "$file"
}

for ra_dir in "${ROOT}/home/ark/.config/retroarch" "${ROOT}/home/ark/.config/retroarch32"; do
    [ -d "$ra_dir" ] || continue
    ra_sub=$(basename "$ra_dir")
    shader_file="/home/ark/.config/${ra_sub}/shaders/shaders/sharp-bilinear-simple.glsl"
    if [ -f "${ra_dir}/shaders/shaders/sharp-bilinear-simple.glsl" ]; then
        for core2d in "FCEUmm" "Nestopia" "QuickNES" "Snes9x" "Snes9x 2010" "Snes9x 2005" "mGBA" "gpSP" "vba-next" "Gambatte" "TGB Dual" "SameBoy" "Genesis Plus GX" "PicoDrive" "Beetle PCE Fast" "Beetle PCE" "Mednafen PCE Fast" "FinalBurn Neo" "MAME 2003-Plus" "MAME 2003" "Stella" "Stella 2014" "Handy" "Beetle Lynx" "Beetle NeoPop" "Beetle VB" "NXEngine" "ProSystem" "Atari800" "PUAE" "PUAE 2021" "DOSBox-pure" "DOSBox-SVN" "EasyRPG" "ScummVM"; do
            mkdir -p "${ra_dir}/config/${core2d}" 2>/dev/null || true
            cat > "${ra_dir}/config/${core2d}/${core2d}.glslp" << SHP
shaders = 1
shader0 = ${shader_file}
filter_linear0 = true
SHP
        done
    fi
    for core3d in "PCSX-ReARMed" "Mupen64Plus-Next" "Flycast"; do
        mkdir -p "${ra_dir}/config/${core3d}" 2>/dev/null || true
        rm -f "${ra_dir}/config/${core3d}/${core3d}.glslp" 2>/dev/null || true
        printf 'video_shader_enable = "false"\nvideo_smooth = "true"\n' > "${ra_dir}/config/${core3d}/${core3d}.cfg"
    done
    for corefp in "TyrQuake" "PrBoom"; do
        mkdir -p "${ra_dir}/config/${corefp}" 2>/dev/null || true
        rm -f "${ra_dir}/config/${corefp}/${corefp}.glslp" 2>/dev/null || true
        printf 'video_shader_enable = "false"\nvideo_smooth = "false"\n' > "${ra_dir}/config/${corefp}/${corefp}.cfg"
    done

    # GBA 3:2 exact aspect ratio content-dir override (ASPECT_RATIO_3_2 = 7)
    for gbacore in "gpSP" "mGBA" "VBA-M" "VBA Next" "Beetle GBA" "arq_gba" "gpsp_ezode_mod" "mgba_rumble"; do
        mkdir -p "${ra_dir}/config/${gbacore}" 2>/dev/null || true
        printf 'aspect_ratio_index = "7"\n' > "${ra_dir}/config/${gbacore}/gba.cfg"
    done

    # Core .opt overrides (TyrQuake HD + colored light, PS1 NEON 2x + Speed Hack, N64 GLideN64 480p, Flycast 4x Aniso, Amiga PUAE, GBA color, SNES, NES)
    mkdir -p "${ra_dir}/config/PCSX-ReARMed" "${ra_dir}/config/Mupen64Plus-Next" "${ra_dir}/config/Flycast" "${ra_dir}/config/TyrQuake" "${ra_dir}/config/mGBA" "${ra_dir}/config/Gambatte" "${ra_dir}/config/Snes9x" "${ra_dir}/config/Snes9x 2010" "${ra_dir}/config/FCEUmm" "${ra_dir}/config/Nestopia" "${ra_dir}/config/PUAE" "${ra_dir}/config/PUAE 2021" 2>/dev/null || true
    printf 'puae_model = "auto"\npuae_video_standard = "auto"\n' > "${ra_dir}/config/PUAE/PUAE.opt"
    printf 'puae_model = "auto"\npuae_video_standard = "auto"\n' > "${ra_dir}/config/PUAE 2021/PUAE 2021.opt"
    cat > "${ra_dir}/config/TyrQuake/TyrQuake.opt" << 'TQ_OPT'
tyrquake_resolution = "640x480"
tyrquake_colored_lighting = "enabled"
tyrquake_rumble = "enabled"
TQ_OPT
    cat > "${ra_dir}/config/PCSX-ReARMed/PCSX-ReARMed.opt" << 'PSX_OPT'
pcsx_rearmed_drc = "enabled"
pcsx_rearmed_neon_enhancement_enable = "enabled"
pcsx_rearmed_neon_enhancement_no_main = "enabled"
pcsx_rearmed_dithering = "disabled"
pcsx_rearmed_neon_interlace_enable = "disabled"
pcsx_rearmed_frameskip_type = "disabled"
pcsx_rearmed_frameskip = "0"
pcsx_rearmed_gpu_slow_booting = "disabled"
pcsx_rearmed_show_bios_bootlogo = "disabled"
PSX_OPT
    cat > "${ra_dir}/config/Mupen64Plus-Next/Mupen64Plus-Next.opt" << 'N64_OPT'
mupen64plus-rdp-plugin = "gliden64"
mupen64plus-rsp-plugin = "hle"
mupen64plus-169screensize = "640x480"
mupen64plus-43screensize = "640x480"
mupen64plus-next-resolution = "640x480"
mupen64plus-aspect = "4:3"
mupen64plus-BilinearMode = "standard"
mupen64plus-EnableFBEmulation = "True"
mupen64plus-MaxTxCacheSize = "8000"
N64_OPT
    cat > "${ra_dir}/config/Flycast/Flycast.opt" << 'DC_OPT'
flycast_internal_resolution = "640x480"
flycast_anisotropic_filtering = "4"
flycast_cable_type = "VGA (RGB)"
flycast_threaded_rendering = "enabled"
flycast_widescreen_hack = "disabled"
flycast_alpha_sorting = "per-triangle (normal)"
DC_OPT
done

for core_cfg in \
    "${ROOT}/home/ark/.config/retroarch/retroarch-core-options.cfg" \
    "${ROOT}/home/ark/.config/retroarch32/retroarch-core-options.cfg" \
    "${ROOT}/opt/retroarch/config/retroarch-core-options.cfg"; do
    if [ -d "$(dirname "$core_cfg")" ]; then
        touch "$core_cfg" 2>/dev/null || continue
        sed -i '/^pcsx_rearmed_enhancement_enable/d;/^pcsx_rearmed_enhancement_no_main/d' "$core_cfg" 2>/dev/null || true
        set_ra_opt "$core_cfg" "pcsx_rearmed_drc" "enabled"
        set_ra_opt "$core_cfg" "pcsx_rearmed_neon_enhancement_enable" "enabled"
        set_ra_opt "$core_cfg" "pcsx_rearmed_neon_enhancement_no_main" "enabled"
        set_ra_opt "$core_cfg" "puae_model" "auto"
        set_ra_opt "$core_cfg" "pcsx_rearmed_dithering" "disabled"
        set_ra_opt "$core_cfg" "pcsx_rearmed_neon_interlace_enable" "disabled"
        set_ra_opt "$core_cfg" "pcsx_rearmed_frameskip" "0"
        set_ra_opt "$core_cfg" "flycast_internal_resolution" "640x480"
        set_ra_opt "$core_cfg" "flycast_anisotropic_filtering" "4"
        set_ra_opt "$core_cfg" "flycast_cable_type" "VGA (RGB)"
        set_ra_opt "$core_cfg" "flycast_threaded_rendering" "enabled"
        set_ra_opt "$core_cfg" "flycast_widescreen_hack" "disabled"
        set_ra_opt "$core_cfg" "mupen64plus-next-resolution" "640x480"
        set_ra_opt "$core_cfg" "mupen64plus-43screensize" "640x480"
        set_ra_opt "$core_cfg" "mupen64plus-169screensize" "640x480"
        set_ra_opt "$core_cfg" "mupen64plus-rdp-plugin" "gliden64"
        set_ra_opt "$core_cfg" "mupen64plus-rsp-plugin" "hle"
        set_ra_opt "$core_cfg" "mupen64plus-BilinearMode" "standard"
        set_ra_opt "$core_cfg" "mupen64plus-EnableFBEmulation" "True"
        set_ra_opt "$core_cfg" "mgba_color_correction" "GBA"
        set_ra_opt "$core_cfg" "mgba_interframe_blending" "smart"
        set_ra_opt "$core_cfg" "mgba_idle_optimization" "Remove Known"
        set_ra_opt "$core_cfg" "mgba_audio_low_pass_filter" "enabled"
        set_ra_opt "$core_cfg" "snes9x_audio_interpolation" "gaussian"
        set_ra_opt "$core_cfg" "pcsx_rearmed_gpu_slow_booting" "disabled"
        set_ra_opt "$core_cfg" "pcsx_rearmed_show_bios_bootlogo" "disabled"
        set_ra_opt "$core_cfg" "gambatte_gb_colorization" "auto"
        set_ra_opt "$core_cfg" "gambatte_mix_frames" "accurate"
        set_ra_opt "$core_cfg" "snes9x_hires_blend" "merge"
        set_ra_opt "$core_cfg" "snes9x_2010_blend_hires" "enabled"
        set_ra_opt "$core_cfg" "fceumm_palette" "asqrealc"
        set_ra_opt "$core_cfg" "fceumm_nospritelimit" "enabled"
        set_ra_opt "$core_cfg" "nestopia_palette" "cxa2025as"
        set_ra_opt "$core_cfg" "nestopia_nospritelimit" "enabled"
        set_ra_opt "$core_cfg" "tyrquake_resolution" "640x480"
        set_ra_opt "$core_cfg" "tyrquake_colored_lighting" "enabled"
        set_ra_opt "$core_cfg" "tyrquake_rumble" "enabled"
    fi
done

# Standalone NDS DraStic (HiRes 3D + Threaded 3D + L2 Swap Screens / R2 Orientation B)
for dcfg in \
    "${ROOT}/opt/drastic/config/drastic.cfg" \
    "${ROOT}/opt/drastic/config/drastic.cf2" \
    "${ROOT}/opt/drastic-kk/config/drastic.cfg" \
    "${ROOT}/opt/drastic-kk/config/drastic.cf2" \
    "${ROOT}/opt/advanceddrastic/config/drastic.cfg" \
    "${ROOT}/opt/advanceddrastic/config/drastic.cf2"; do
    if [ -f "$dcfg" ]; then
        sed -i 's/^threaded_3d = .*/threaded_3d = 1/;s/^hires_3d = .*/hires_3d = 1/;s/^frameskip_type = .*/frameskip_type = 1/;s/^frameskip_value = .*/frameskip_value = 1/;s/^disable_edge_marking = .*/disable_edge_marking = 0/;s/^controls_b\[CONTROL_INDEX_SWAP_SCREENS\] = .*/controls_b[CONTROL_INDEX_SWAP_SCREENS] = 1030/;s/^controls_b\[CONTROL_INDEX_SWAP_ORIENTATION_B\] = .*/controls_b[CONTROL_INDEX_SWAP_ORIENTATION_B] = 1031/' "$dcfg" 2>/dev/null || true
    fi
done

for mcfg in "${ROOT}/home/ark/.config/mupen64plus/mupen64plus.cfg" "${ROOT}/opt/mupen64plus/mupen64plus.cfg"; do
    if [ -f "$mcfg" ]; then
        sed -i 's/^ScreenWidth = .*/ScreenWidth = 1024/;s/^ScreenHeight = .*/ScreenHeight = 768/' "$mcfg" 2>/dev/null || true
    fi
done

for fcfg in "${ROOT}/home/ark/.config/flycast/emu.cfg" "${ROOT}/opt/flycast/emu.cfg"; do
    if [ -f "$fcfg" ]; then
        sed -i 's/^rend.WideScreen = .*/rend.WideScreen = 0/;s/^rend.Anisotropic = .*/rend.Anisotropic = 4/;s/^rend.Resolution = .*/rend.Resolution = 640x480/' "$fcfg" 2>/dev/null || true
    fi
done

# Run depmod inside chroot if available so module map is 100% synced
if [ -x "${ROOT}/sbin/depmod" ]; then
    chroot "${ROOT}" /sbin/depmod -a 4.4.189 2>/dev/null || true
fi

# Permissions cleanup
chmod 755 "${ROOT}/home/ark" 2>/dev/null || true
chown -R ark:ark "${ROOT}/home/ark" 2>/dev/null || true

rm -f "${ROOT}/etc/.darkos_r36ux_ready_v1" "${ROOT}/etc/.darkos_r36ux_ready_v2" "${ROOT}/etc/.darkos_r36ux_ready_v3" "${ROOT}/etc/.darkos_r36ux_ready_v4" 2>/dev/null || true
touch "$READY_FLAG" 2>/dev/null || true
rm -f "${BOOT}/force_update" 2>/dev/null || true

echo "=== R36 Ultra X Setup Finished at $(date) ===" >> "$LOG"
sync
"""


def main():
    BOOT_BAK.mkdir(parents=True, exist_ok=True)

    # 1. Back up legacy R36S boot files from E:\
    legacy_items = [
        "Image",
        "boot.ini",
        "boot.ini.default",
        "boot.ini.overclock_broken_bak",
        "darkos_re_update.tar.gz",
        "ogage_fn.bin",
        "logo.bmp",
        "low_battery.bmp",
        "autorun.sh",
        "rg351mp-uboot.dtb",
        "rg351v-uboot.dtb",
        "rk3326-r36s-linux.dtb",
        "rk3326-r36s-type2-panel1-with-amp-linux.dtb",
        "dtb",
    ]
    for name in legacy_items:
        p = E_ROOT / name
        dst = BOOT_BAK / name
        if p.exists() and not dst.exists():
            shutil.move(str(p), str(dst))
            print(f"Backed up E:\\{name} -> {dst}")

    # 2. Deploy R36 Ultra X kernel (4.4.189 arkos4clone_fix) & DTB
    img_src = ARKOS_REPO / "boot/dArkOS/consoles/kernel/arkos4clone_fix/Image"
    dtb_src = ARKOS_REPO / "boot/dArkOS/consoles/r36ultrax/rk3326-r36ultrax-linux.dtb"
    logo_src = ARKOS_REPO / "boot/dArkOS/consoles/logo/768P/logo.bmp"
    tar_src = PAYLOAD_DIR / "r36ux_payload.tar.gz"
    clone_src = PAYLOAD_DIR / "clone.sh"

    for req in (img_src, dtb_src, logo_src, tar_src, clone_src):
        assert req.exists(), f"Missing required asset: {req}"

    shutil.copy2(img_src, E_ROOT / "Image")
    shutil.copy2(dtb_src, E_ROOT / "rk3326-r36ultrax-linux.dtb")
    shutil.copy2(logo_src, E_ROOT / "logo.bmp")
    shutil.copy2(logo_src, E_ROOT / "logo_kernel.bmp")
    shutil.copy2(tar_src, E_ROOT / "r36ux_payload.tar.gz")
    shutil.copy2(clone_src, E_ROOT / "clone.sh")
    if Path("G:/tools").exists():
        for tname in ("RGB Joystick Lights.sh", "DLIIIV Music Studio.sh", "Switch to DLIIIV OS.sh"):
            pass
    # Write tools directly to G:\tools & create clean G:\music / G:\movies
    if Path("G:/tools").exists():
        (Path("G:/tools") / "RGB Joystick Lights.sh").write_bytes(
            b"#!/bin/bash\nexport SDL_VIDEODRIVER=kmsdrm\nexec /opt/dliiiv/dliiiv-os --tab rgb\n"
        )
        (Path("G:/tools") / "DLIIIV Music Studio.sh").write_bytes(
            b"#!/bin/bash\nexport SDL_VIDEODRIVER=kmsdrm\nexec /opt/dliiiv/dliiiv-os --tab music\n"
        )
        (Path("G:/tools") / "Switch to DLIIIV OS.sh").write_bytes(
            b"#!/bin/bash\nsudo rm -f /opt/dliiiv/.use_emulationstation\nsudo systemctl restart emulationstation\n"
        )
    Path("G:/music").mkdir(exist_ok=True)
    Path("G:/movies").mkdir(exist_ok=True)
    for g350_cache in Path("G:/ports/PortMaster").glob("*g350*.env"):
        g350_cache.unlink(missing_ok=True)

    # 3. Write UNIX LF boot.ini, boot.ini.default, .console, autorun.sh, force_update
    (E_ROOT / "boot.ini").write_bytes(BOOT_INI.replace("\r\n", "\n").encode("utf-8"))
    (E_ROOT / "boot.ini.default").write_bytes(BOOT_INI.replace("\r\n", "\n").encode("utf-8"))
    (E_ROOT / ".console").write_bytes(b"r36ultrax\n")
    (E_ROOT / "autorun.sh").write_bytes(AUTORUN_SH.replace("\r\n", "\n").encode("utf-8"))
    (E_ROOT / "force_update").write_bytes(b"dliiiv_v5\n")

    print("Deployed all DLIIIV OS + R36 Ultra X v5 boot assets onto E:\\ and G:\\ successfully.")


if __name__ == "__main__":
    main()
