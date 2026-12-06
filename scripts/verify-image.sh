#!/usr/bin/env bash
set -euo pipefail
image=$(realpath -- "$1")
out=$(realpath -- "$2")
profile="${3:-base}"
test -f "$image"
mnt=$(mktemp -d)
loop=
cleanup() {
    if mountpoint -q "$mnt"; then sudo umount "$mnt"; fi
    if [[ -n "$loop" ]]; then sudo losetup -d "$loop"; fi
    rmdir "$mnt"
}
trap cleanup EXIT
sfdisk --dump "$image" > "$out/partition-table.txt"
grep -Eq '^label:[[:space:]]+gpt$' "$out/partition-table.txt"
sfdisk --verify "$image"
dd if="$image" bs=512 skip=64 count=1 status=none | \
    python3 -c 'import sys; assert any(sys.stdin.buffer.read()), "No Rockchip boot data at LBA64"'

loop=$(sudo losetup --find --show --read-only --partscan "$image")
sudo udevadm settle
mapfile -t partitions < <(lsblk -lnpo NAME,TYPE "$loop" | awk '$2 == "part" {print $1}')
for partition in "${partitions[@]}"; do
    if [[ $(sudo blkid -s TYPE -o value "$partition") == ext4 ]]; then
        sudo mount -o ro,noload "$partition" "$mnt"
        if [[ -f "$mnt/etc/debian_version" ]]; then break; fi
        sudo umount "$mnt"
    fi
done
mountpoint -q "$mnt"
root="$mnt"
grep -Eq '^VERSION_CODENAME=trixie$' "$root/etc/os-release"
sudo awk -F: '$1=="root" && $2 ~ /^[!*]/ {ok=1} END{exit !ok}' "$root/etc/shadow"
test -f "$root/etc/ssh/sshd_config.d/01-opi-terminal.conf"
test -f "$root/etc/systemd/system/opi-enroll.service"
test -x "$root/usr/local/sbin/opi-enroll"
test -x "$root/usr/local/sbin/opi-diagnostics"
test -x "$root/usr/libexec/opi-control"
test -s "$root/usr/share/opi-terminal/hotspot-defaults.json"
test ! -f "$root/etc/ssh/ssh_host_ed25519_key"
test -x "$root/usr/sbin/sshd"
test -x "$root/usr/sbin/NetworkManager"
file "$root/usr/bin/bash" | grep -Ei 'ARM aarch64|ARM64'
test -s "$root/boot/boot.scr"
test -s "$root/boot/armbianEnv.txt"
mapfile -t configs < <(find "$root/boot" -maxdepth 1 -name 'config-*')
test "${#configs[@]}" -eq 1
version="${configs[0]##*/config-}"
modules="$root/lib/modules/$version"
test -d "$modules"
test -s "$modules/modules.dep"
test -s "$root/boot/vmlinuz-$version"
test -s "$root/boot/initrd.img-$version"
dtb="$root/boot/dtb/rockchip/rk3566-orangepi-3b-v1.1.dtb"
fdtget "$dtb" / compatible | grep -qw xunlong,orangepi-3b-v1.1
dtc -q -I dtb -O dts "$dtb" -o "$out/rk3566-orangepi-3b-v1.1.dts"
cp "${configs[0]}" "$out/kernel.config"
for flag in CONFIG_SPI_ROCKCHIP CONFIG_I2C_RK3X CONFIG_DRM_PANEL_MIPI_DBI \
    CONFIG_DRM_FBDEV_EMULATION CONFIG_PWM_GPIO CONFIG_BACKLIGHT_PWM \
    CONFIG_TOUCHSCREEN_GOODIX CONFIG_USB_SERIAL_CP210X CONFIG_USB_SERIAL_CH341 \
    CONFIG_USB_SERIAL_FTDI_SIO CONFIG_WLAN_UWE5622 CONFIG_CFG80211 CONFIG_FB; do
    grep -E "^$flag=[ym]$" "$out/kernel.config"
done > "$out/driver-evidence.txt"
for pattern in panel-mipi-dbi goodix cp210x ch341 ftdi_sio sprdwl; do
    if [[ -f "$modules/modules.builtin" ]] && grep -E "/${pattern}[^/]*\.ko$" "$modules/modules.builtin"; then
        continue
    fi
    find "$modules" -type f -name "$pattern*.ko*" | sed "s|$root/||" | grep .
done >> "$out/driver-evidence.txt"
find "$root/usr/lib/firmware" -type f \( -iname '*wcnmodem*' -o -iname '*wifi_2355*' \) \
    | sed "s|$root/||" | grep . >> "$out/driver-evidence.txt"
if [[ "$profile" != base ]]; then
    plugins=/usr/lib/aarch64-linux-gnu/qt6/plugins
    test -x "$root/usr/bin/opi-terminal"
    test -f "$root/usr/lib/systemd/system/opi-terminal.service"
    test -f "$root/usr/lib/udev/rules.d/70-opi-terminal-input.rules"
    test -s "$root/$plugins/platforms/libqlinuxfb.so"
    test -s "$root/$plugins/generic/libqevdevtouchplugin.so"
    readelf -h "$root/usr/bin/opi-terminal" > "$out/qt-image-elf.txt"
    grep -q AArch64 "$out/qt-image-elf.txt"
    lddtree -R "$root" /usr/bin/opi-terminal "$plugins/platforms/libqlinuxfb.so" \
        "$plugins/generic/libqevdevtouchplugin.so" > "$out/qt-image-linked.txt"
    test -s "$out/qt-image-linked.txt"
    # Shared QPA plugins have no PT_INTERP. Only unresolved dependency rows fail.
    if grep -Eq '^[[:space:]]+[^[:space:]]+[[:space:]]+=>[[:space:]]+None([[:space:]]|$)' "$out/qt-image-linked.txt"; then
        cat "$out/qt-image-linked.txt"
        exit 1
    fi
fi
if [[ "$profile" == hardware ]]; then
    test -f "$root/etc/opi-terminal/display.env"
    test -f "$root/boot/overlay-user/opi-terminal.dtbo"
    sha256sum "$root/usr/lib/firmware/sitronix,st7796u.bin" > "$out/lcd-firmware-image.txt"
    test -s "$root/boot/uInitrd"
    lsinitramfs "$root/boot/initrd.img-$version" > "$out/initramfs-files.txt"
    grep -Fq 'lib/firmware/sitronix,st7796u.bin' "$out/initramfs-files.txt"
    fdtoverlay -i "$dtb" -o "$out/hardware/opi-terminal-merged.dtb" \
        "$root/boot/overlay-user/opi-terminal.dtbo"
    python3 "$(dirname "$0")/verify-overlay.py" "$out/hardware/opi-terminal-merged.dtb" \
        "$out/hardware/resolved-hardware.json"
    dtc -q -I dtb -O dts "$out/hardware/opi-terminal-merged.dtb" \
        -o "$out/hardware/opi-terminal-merged.dts"
    grep -Eq '^user_overlays=.*\bopi-terminal\b' "$root/boot/armbianEnv.txt"
fi
cp "$root/usr/share/opi-terminal/versions.lock" "$out/versions.lock"
dpkg-query --admindir="$root/var/lib/dpkg" -W -f='${Package}\t${Version}\t${Architecture}\n' > "$out/packages.tsv"
{
    printf '# Armbian %s image static checks\n\n' "$profile"
    printf 'Kernel %s. Ubuntu runner image %s.\n\n' "$version" "${ImageVersion:-unknown}"
    printf 'GPT, Rockchip boot area, read-only ext4, Debian 13 arm64, matching boot and module files, v1.1 DTB, SSH and module inventory checked.\n\n'
    printf 'Pending on Orange Pi 3B V1.1.1: TF/eMMC boot, Ethernet, SSH enrollment, USB serial I/O and Wi-Fi AP.\n\n'
    if [[ "$profile" == hardware ]]; then
        printf 'Compiled overlay, merged device tree and initramfs firmware checked. LCD updates and GT911 input require on-board verification.\n'
    else
        printf 'LCD and GT911 are disabled in this image profile.\n'
    fi
} > "$out/test-report.md"
printf '# Build report\n\nRun %s/%s/actions/runs/%s\n\nSource commit %s\n\nKernel %s\n' \
    "$GITHUB_SERVER_URL" "$GITHUB_REPOSITORY" "$GITHUB_RUN_ID" "$GITHUB_SHA" "$version" > "$out/build-report.md"
