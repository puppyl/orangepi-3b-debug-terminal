#!/usr/bin/env bash
set -euo pipefail
test "${GITHUB_ACTIONS:-}" = true
test "${RUNNER_OS:-}" = Linux
uname -a
df -h "$GITHUB_WORKSPACE"
free -h
nproc
docker system df

# Remove only fixed locations for preinstalled SDKs unrelated to this build.
for sdk in /usr/local/lib/android /usr/share/dotnet /opt/ghc /usr/local/share/boost; do
    if [[ -d "$sdk" ]]; then
        sudo rm -rf -- "$sdk"
    fi
done
df -h "$GITHUB_WORKSPACE"
sudo modprobe loop
sudo losetup --find
sudo mountpoint -q /
sudo apt-get update
sudo apt-get install -y device-tree-compiler u-boot-tools python3-yaml xz-utils pax-utils
