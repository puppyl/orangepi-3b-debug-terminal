#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
arm="$project/.armbian"
out="$project/out"
overlay="$arm/userpatches/overlay"
# shellcheck source=../config/build.conf
source "$project/config/build.conf"
# shellcheck source=../config/versions.lock
source "$project/config/versions.lock"

start=$(date +%s)
test "$(git -C "$arm" rev-parse HEAD)" = "$ARMBIAN_COMMIT"
mkdir -p "$overlay" "$out"
cp -a "$project/rootfs" "$overlay/"
cp "$project/config/"{packages.list,versions.lock} "$overlay/"
printf '%s\n' "$GITHUB_SHA" > "$overlay/build-id"
install -m 0755 "$project/armbian/userpatches/customize-image.sh" "$arm/userpatches/customize-image.sh"

cd "$arm"
sudo ./compile.sh requirements
sudo chown -R "$(id -u):$(id -g)" .
./compile.sh build \
    BOARD="$BOARD" BRANCH="$BRANCH" RELEASE="$RELEASE" \
    KERNELBRANCH="tag:$LINUX_TAG" \
    BUILD_MINIMAL=yes BUILD_DESKTOP=no KERNEL_CONFIGURE=no \
    COMPRESS_OUTPUTIMAGE=no EXPERT=yes SHARE_LOG=no \
    2>&1 | tee "$out/armbian-console.log"
mapfile -t images < <(find output/images -maxdepth 1 -type f -name '*.img' | sort)
if (( ${#images[@]} != 1 )); then
    printf 'Expected one raw Armbian image, found %s\n' "${#images[@]}" >&2
    exit 1
fi
image="${images[0]}"
bash "$project/scripts/verify-image.sh" "$image" "$out"
asset="OrangePi3B-v${BOARD_REVISION}_Armbian-Trixie_base_${GITHUB_RUN_NUMBER}-${GITHUB_RUN_ATTEMPT}.img.xz"
image_size=$(stat -c %s "$image")
xz -T2 -4 -c -- "$image" > "$out/$asset"
xz -t -- "$out/$asset"
rm -- "$image"
(
    cd "$out"
    sha256sum "$asset" > "$asset.sha256"
    sha256sum -c "$asset.sha256"
)
python3 "$project/scripts/image-manifest.py" "$out" "$asset" "$image_size" "$start"
test "$(stat -c %s "$out/$asset")" -lt 2147483648
