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
install -D -m 0755 "$pack/rootfs/usr/local/sbin/opi-enroll" /usr/local/sbin/opi-enroll
install -D -m 0644 "$pack/rootfs/etc/systemd/system/opi-enroll.service" /etc/systemd/system/opi-enroll.service
install -D -m 0644 "$pack/rootfs/etc/ssh/sshd_config.d/01-opi-terminal.conf" /etc/ssh/sshd_config.d/01-opi-terminal.conf
systemctl enable opi-enroll.service ssh.service NetworkManager.service
systemctl mask serial-getty@ttyS2.service
install -D -m 0644 "$pack/versions.lock" /usr/share/opi-terminal/versions.lock
install -D -m 0644 "$pack/build-id" /usr/share/opi-terminal/build-id
apt-get clean
