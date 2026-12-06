#!/usr/bin/env bash
set -euo pipefail
cd -- "$1"
case "$PROFILE" in base|qt-base|hardware) ;; *) exit 2;; esac
case "$SOURCE" in source) flavor="$PROFILE";; official) flavor="$PROFILE-official";; *) exit 2;; esac
manifest_commit=$(jq -r '.source_commit' build-manifest.json)
test "$manifest_commit" = "$GITHUB_SHA"
sha256sum -c ./*.img.xz.sha256

shopt -s nullglob
assets=(./*.img.xz ./*.sha256 ./*.md ./*.json ./*.tsv ./*.txt ./*.dts hardware.yaml versions.lock kernel.config)
if [[ -d hardware ]]; then
    (cd hardware && sha256sum -c ./*.sha256)
    assets+=(./hardware/*)
fi
if [[ -d qt ]]; then
    (cd qt && sha256sum -c SHA256SUMS)
    assets+=(./qt/*.deb ./qt/opi-terminal ./qt/SHA256SUMS ./qt/opi-ctest.log)
fi
tag="v0.1.0-${flavor}.${GITHUB_RUN_NUMBER}.${GITHUB_RUN_ATTEMPT}"
gh release create "$tag" --repo "$GITHUB_REPOSITORY" --target "$manifest_commit" \
    --prerelease --title "Orange Pi 3B ${flavor} ${GITHUB_RUN_NUMBER}" \
    --notes-file test-report.md "${assets[@]}"
