#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
test "$(dpkg --print-architecture)" = arm64
test "$( . /etc/os-release && echo "$VERSION_CODENAME" )" = trixie
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    cmake ninja-build g++ binutils qt6-base-dev qt6-base-dev-tools qt6-serialport-dev \
    qt6-qpa-plugins fonts-dejavu-core
cmake -S app -B /tmp/opi-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build /tmp/opi-cmake --parallel 3
ctest --test-dir /tmp/opi-cmake --output-on-failure --output-log /tmp/opi-ctest.log
version=$(sed -nE 's/^project\(opi_terminal VERSION ([0-9.]+) .*/\1/p' app/CMakeLists.txt)
test -n "$version"
mkdir -p out/qt
cp /tmp/opi-ctest.log out/qt/
stage=$(mktemp -d)
DESTDIR="$stage" cmake --install /tmp/opi-cmake
install -D -m 0755 app/packaging/postinst "$stage/DEBIAN/postinst"
install -D -m 0755 app/packaging/prerm "$stage/DEBIAN/prerm"
install -D -m 0755 app/packaging/opi-control "$stage/usr/libexec/opi-control"
install -D -m 0755 app/packaging/opi-launch "$stage/usr/libexec/opi-launch"
install -D -m 0644 app/packaging/opi-terminal.service "$stage/usr/lib/systemd/system/opi-terminal.service"
install -D -m 0644 app/packaging/70-opi-terminal-input.rules "$stage/usr/lib/udev/rules.d/70-opi-terminal-input.rules"
install -D -m 0440 app/packaging/opi-terminal.sudoers "$stage/etc/sudoers.d/opi-terminal"
cat > "$stage/DEBIAN/control" <<EOF
Package: opi-terminal
Version: $version-1
Architecture: arm64
Maintainer: Orange Pi 3B Debug Terminal contributors
Depends: libqt6core6t64 (>= 6.8), libqt6gui6 (>= 6.8), libqt6widgets6 (>= 6.8), libqt6network6 (>= 6.8), libqt6serialport6 (>= 6.8), qt6-qpa-plugins, libc6, libstdc++6, fonts-dejavu-core, adduser, sudo, network-manager, dnsmasq-base, iw, python3, systemd, udev
Section: utils
Priority: optional
Description: Qt Widgets debug terminal for the Orange Pi 3B SPI LCD
 LinuxFB display tests, Goodix touch tests, USB serial and hotspot controls.
EOF
plugin=/usr/lib/aarch64-linux-gnu/qt6/plugins/platforms/libqlinuxfb.so
test -s "$plugin"
test -s /usr/lib/aarch64-linux-gnu/qt6/plugins/generic/libqevdevtouchplugin.so
readelf -h "$stage/usr/bin/opi-terminal" | tee out/qt/elf-header.txt | grep -q AArch64
readelf -l "$stage/usr/bin/opi-terminal" > out/qt/elf-program-headers.txt
grep -q '/lib/ld-linux-aarch64.so.1' out/qt/elf-program-headers.txt
readelf --version-info "$stage/usr/bin/opi-terminal" > out/qt/elf-symbol-versions.txt
ldd "$plugin" "$stage/usr/bin/opi-terminal" > out/qt/ldd.txt
if grep -q 'not found' out/qt/ldd.txt; then cat out/qt/ldd.txt; exit 1; fi
package="out/qt/opi-terminal_${version}-1_arm64.deb"
dpkg-deb --root-owner-group --build "$stage" "$package"
dpkg-deb --info "$package" > out/qt/deb-info.txt
dpkg-deb --contents "$package" > out/qt/deb-contents.txt
cp "$stage/usr/bin/opi-terminal" out/qt/
dpkg-query -W -f='${Package}\t${Version}\t${Architecture}\n' > out/qt/packages.tsv
(
    cd out/qt
    sha256sum ./*.deb ./opi-terminal > SHA256SUMS
    sha256sum -c SHA256SUMS
)
