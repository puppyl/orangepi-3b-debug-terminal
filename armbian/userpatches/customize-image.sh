#!/bin/bash
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
pack=/tmp/overlay
test "$1" = trixie
test "$3" = orangepi3b
test "$5" = arm64

usermod --password '!' root
mapfile -t packages < "$pack/packages.list"
apt-get update
apt-get install -y --no-install-recommends "${packages[@]}"
for program in opi-enroll opi-diagnostics; do
    install -D -m 0755 "$pack/rootfs/usr/local/sbin/$program" "/usr/local/sbin/$program"
done
for unit in opi-enroll opi-ssh-host-keys; do
    install -D -m 0644 "$pack/rootfs/etc/systemd/system/$unit.service" "/etc/systemd/system/$unit.service"
done
install -D -m 0644 "$pack/rootfs/etc/ssh/sshd_config.d/01-opi-terminal.conf" /etc/ssh/sshd_config.d/01-opi-terminal.conf
systemctl enable opi-enroll.service opi-ssh-host-keys.service ssh.service NetworkManager.service
systemctl mask serial-getty@ttyS2.service
rm -f /etc/ssh/ssh_host_*_key /etc/ssh/ssh_host_*_key.pub

install -D -m 0644 "$pack/versions.lock" /usr/share/opi-terminal/versions.lock
install -D -m 0644 "$pack/build-id" /usr/share/opi-terminal/build-id
install -D -m 0644 "$pack/hardware.yaml" /usr/share/opi-terminal/hardware.yaml
install -D -m 0644 "$pack/hotspot-defaults.json" /usr/share/opi-terminal/hotspot-defaults.json
if [[ -f "$pack/opi-terminal.deb" ]]; then
    install -m 0644 "$pack/opi-terminal.deb" /tmp/opi-terminal.deb
    apt-get install -y --no-install-recommends /tmp/opi-terminal.deb
    rm /tmp/opi-terminal.deb
else
    install -D -m 0755 "$pack/opi-control" /usr/libexec/opi-control
fi
ln -sfn /usr/libexec/opi-control /usr/local/sbin/opi-hotspot
if [[ -f "$pack/opi-terminal.dtbo" ]]; then
    install -D -m 0644 "$pack/opi-terminal.dtbo" /boot/overlay-user/opi-terminal.dtbo
    test -f /boot/armbianEnv.txt
    sed -i '/^user_overlays=/d' /boot/armbianEnv.txt
    printf 'user_overlays=opi-terminal\n' >> /boot/armbianEnv.txt
    install -D -m 0644 "$pack/sitronix,st7796u.bin" /usr/lib/firmware/sitronix,st7796u.bin
    install -D -m 0644 "$pack/display.env" /etc/opi-terminal/display.env
    install -D -m 0755 "$pack/opi-panel-initramfs" /etc/initramfs-tools/hooks/opi-panel
    update-initramfs -u -k all
fi
apt-get clean
