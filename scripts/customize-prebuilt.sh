#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
test "$(uname -m)" = aarch64
image="$1"
overlay="$2"
customize="$3"
lock="$4"
# shellcheck source=../config/prebuilt.lock
source "$lock"

tmp=$(mktemp -d -p "$RUNNER_TEMP" opi-image.XXXXXXXX)
root="$tmp/root"
mkdir "$root"
loop=
cleanup() {
    if mountpoint -q "$root"; then sudo umount -R "$root"; fi
    if [[ -n "$loop" ]]; then sudo losetup -d "$loop"; fi
}
trap cleanup EXIT

archive="$tmp/input.img.xz"
curl --proto '=https' --proto-redir '=https' --fail --show-error --silent --location \
    --retry 3 --output "$archive" "$ARMBIAN_IMAGE_URL"
printf '%s  %s\n' "$ARMBIAN_IMAGE_SHA256" "$archive" | sha256sum -c -
xz -d -c -- "$archive" > "$image"
rm "$archive"

# Armbian's GPT and bootloader are retained. Expand only the last, single
# root partition of this scratch image to give the Qt install enough space.
sfdisk --json "$image" | python3 -c '
import json,sys
table=json.load(sys.stdin)["partitiontable"]
assert table["label"]=="gpt" and len(table["partitions"])==1, table
assert table["partitions"][0]["start"]>=2048
'
boot_before=$(dd if="$image" bs=512 skip=64 count=1 status=none | sha256sum)
truncate -s +640M -- "$image"
sgdisk -e "$image"
parted --script "$image" resizepart 1 100%
boot_after=$(dd if="$image" bs=512 skip=64 count=1 status=none | sha256sum)
test "$boot_before" = "$boot_after"
sfdisk --verify "$image"
loop=$(sudo losetup --find --show --partscan "$image")
sudo udevadm settle
partition="${loop}p1"
test "$(sudo blkid -s TYPE -o value "$partition")" = ext4
fsck_result=0
sudo e2fsck -fp "$partition" || fsck_result=$?
test "$fsck_result" -le 1
sudo resize2fs "$partition"
sudo mount "$partition" "$root"
grep -x 'VERSION_CODENAME=trixie' "$root/etc/os-release"
mapfile -t kernel_configs < <(find "$root/boot" -maxdepth 1 -name 'config-*')
test "${#kernel_configs[@]}" -eq 1
kernel_version="${kernel_configs[0]##*/config-}"
[[ "$kernel_version" == "$EXPECTED_KERNEL_PREFIX"-* ]]
file "$root/usr/bin/bash" | grep -Ei 'ARM aarch64|ARM64'
fdtget "$root/boot/dtb/rockchip/rk3566-orangepi-3b-v1.1.dtb" / compatible | \
    grep -qw 'xunlong,orangepi-3b-v1.1'

# Package scripts run on native ARM64 inside the mounted target rootfs.
# Keep the host root and its systemd instance outside the chroot.
sudo mount -t proc proc "$root/proc"
sudo mount -t sysfs -o ro sysfs "$root/sys"
sudo mount --rbind /dev "$root/dev"
sudo mount --make-rslave "$root/dev"
sudo mkdir -p "$root/tmp/overlay"
sudo mount --bind "$overlay" "$root/tmp/overlay"
sudo mount -o remount,bind,ro "$root/tmp/overlay"
if [[ -e "$root/etc/resolv.conf" || -L "$root/etc/resolv.conf" ]]; then
    sudo mv -- "$root/etc/resolv.conf" "$tmp/resolv.conf"
fi
sudo cp -L /etc/resolv.conf "$root/etc/resolv.conf"
if [[ -e "$root/usr/sbin/policy-rc.d" || -L "$root/usr/sbin/policy-rc.d" ]]; then
    sudo mv -- "$root/usr/sbin/policy-rc.d" "$tmp/policy-rc.d"
fi
printf '#!/bin/sh\nexit 101\n' | sudo tee "$root/usr/sbin/policy-rc.d" >/dev/null
sudo chmod 0755 "$root/usr/sbin/policy-rc.d"
sudo install -m 0755 "$customize" "$root/tmp/opi-customize.sh"
sudo chroot "$root" /tmp/opi-customize.sh trixie rockchip64 orangepi3b no arm64
sudo sed -i '/^console=/d' "$root/boot/armbianEnv.txt"
printf 'console=serial\n' | sudo tee -a "$root/boot/armbianEnv.txt" >/dev/null
if [[ -x "$root/usr/sbin/netplan" ]]; then
    sudo install -d "$root/etc/netplan"
    printf 'network:\n  version: 2\n  renderer: NetworkManager\n' | \
        sudo tee "$root/etc/netplan/99-opi-terminal.yaml" >/dev/null
    sudo chmod 0600 "$root/etc/netplan/99-opi-terminal.yaml"
fi
sudo rm -- "$root/tmp/opi-customize.sh" "$root/usr/sbin/policy-rc.d" "$root/etc/resolv.conf"
if [[ -e "$tmp/policy-rc.d" || -L "$tmp/policy-rc.d" ]]; then
    sudo mv -- "$tmp/policy-rc.d" "$root/usr/sbin/policy-rc.d"
fi
if [[ -e "$tmp/resolv.conf" || -L "$tmp/resolv.conf" ]]; then
    sudo mv -- "$tmp/resolv.conf" "$root/etc/resolv.conf"
fi
sudo umount -R "$root"
sudo losetup -d "$loop"
loop=
rmdir "$root" "$tmp"
trap - EXIT
