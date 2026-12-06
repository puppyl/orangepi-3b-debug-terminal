#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
arm="$project/.armbian"
out="$project/out"
overlay="$arm/userpatches/overlay"
profile="${1:-base}"
method="${2:-source}"
case "$method" in source|prebuilt) ;; *) echo "Invalid Armbian image source" >&2; exit 2;; esac
case "$profile" in base|qt-base|hardware) ;; *) echo 'Invalid image profile' >&2; exit 2;; esac
# shellcheck source=../config/build.conf
source "$project/config/build.conf"
# shellcheck source=../config/versions.lock
source "$project/config/versions.lock"

start=$(date +%s)
test "$(git -C "$arm" rev-parse HEAD)" = "$ARMBIAN_COMMIT"
mkdir -p "$overlay" "$out"
cp -a "$project/rootfs" "$overlay/"
cp "$project/config/"{hardware.yaml,packages.list,versions.lock} "$overlay/"
cp "$project/config/"{hardware.yaml,versions.lock} "$out/"
if [[ "$method" == prebuilt ]]; then
    cp "$project/config/prebuilt.lock" "$out/versions.lock"
    cp "$out/versions.lock" "$overlay/versions.lock"
fi
install -m 0755 "$project/app/packaging/opi-control" "$overlay/opi-control"
printf '%s\n' "$GITHUB_SHA" > "$overlay/build-id"
install -m 0755 "$project/armbian/userpatches/customize-image.sh" "$arm/userpatches/customize-image.sh"

if [[ "$profile" != base ]]; then
    (cd "$out/qt" && sha256sum -c SHA256SUMS)
    shopt -s nullglob
    packages=("$out"/qt/*_arm64.deb)
    test "${#packages[@]}" -eq 1
    install -m 0644 "${packages[0]}" "$overlay/opi-terminal.deb"
fi
if [[ "$profile" == hardware ]]; then
    python3 "$project/scripts/hardware.py" --output "$out/hardware" --report "$out/hardware-report.md" \
        --defaults "$overlay/hotspot-defaults.json"
    dtc -@ -I dts -O dtb -o "$out/hardware/opi-terminal.dtbo" "$out/hardware/opi-terminal.dtso"
    (cd "$out/hardware" && sha256sum -c ./*.sha256)
    cp -- "$out/hardware/opi-terminal.dtbo" "$out/hardware/sitronix,st7796u.bin" \
        "$out/hardware/display.env" "$overlay/"
    cp "$project/armbian/userpatches/opi-panel-initramfs" "$overlay/"
else
    python3 "$project/scripts/hardware.py" --allow-incomplete --report "$out/hardware-report.md" \
        --defaults "$overlay/hotspot-defaults.json"
fi

if [[ "$method" == prebuilt ]]; then
    image="$out/official-armbian-work.img"
    bash "$project/scripts/customize-prebuilt.sh" "$image" "$overlay" \
        "$arm/userpatches/customize-image.sh" "$project/config/prebuilt.lock" \
        2>&1 | tee "$out/armbian-console.log"
else
    cd "$arm"
    sudo ./compile.sh requirements
    sudo chown -R "$(id -u):$(id -g)" .
    ./compile.sh build \
        BOARD="$BOARD" BRANCH="$BRANCH" RELEASE="$RELEASE" \
        KERNELBRANCH="tag:$LINUX_TAG" NETWORKING_STACK=network-manager DEFAULT_CONSOLE=serial \
        BUILD_MINIMAL=yes BUILD_DESKTOP=no KERNEL_CONFIGURE=no \
        COMPRESS_OUTPUTIMAGE=no EXPERT=yes SHARE_LOG=no \
        2>&1 | tee "$out/armbian-console.log"
    mapfile -t images < <(find output/images -maxdepth 1 -type f -name '*.img' | sort)
    if (( ${#images[@]} != 1 )); then
        printf 'Expected one raw Armbian image, found %s\n' "${#images[@]}" >&2
        exit 1
    fi
    image="${images[0]}"
fi
bash "$project/scripts/verify-image.sh" "$image" "$out" "$profile" 2>&1 | tee "$out/verify-image.log"
asset="OrangePi3B-v${BOARD_REVISION}_Armbian-Trixie_${profile}_${method}_${GITHUB_RUN_NUMBER}-${GITHUB_RUN_ATTEMPT}.img.xz"
image_size=$(stat -c %s "$image")
xz -T2 -4 -c -- "$image" > "$out/$asset"
xz -t -- "$out/$asset"
rm -- "$image"
(
    cd "$out"
    sha256sum "$asset" > "$asset.sha256"
    sha256sum -c "$asset.sha256"
)
python3 "$project/scripts/image-manifest.py" "$out" "$asset" "$image_size" "$start" "$profile" "$method"
test "$(stat -c %s "$out/$asset")" -lt 2147483648
