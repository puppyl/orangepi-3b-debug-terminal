#!/usr/bin/env bash
set -euo pipefail
cd -- "$1"
case "$PROFILE" in base|qt-base|hardware) ;; *) exit 2;; esac
case "$SOURCE" in
    source) flavor="$PROFILE"; image_source=source ;;
    official) flavor="$PROFILE-official"; image_source=prebuilt ;;
    *) exit 2 ;;
esac

build_sha="${FIRMWARE_BUILD_SHA:-$GITHUB_SHA}"
build_run="${FIRMWARE_BUILD_RUN:-$GITHUB_RUN_ID}"
build_number="${FIRMWARE_BUILD_NUMBER:-$GITHUB_RUN_NUMBER}"
build_attempt="${FIRMWARE_BUILD_ATTEMPT:-$GITHUB_RUN_ATTEMPT}"
[[ "$build_sha" =~ ^[a-f0-9]{40}$ ]]
for number in "$build_run" "$build_number" "$build_attempt"; do
    [[ "$number" =~ ^[1-9][0-9]*$ ]]
done
build_url="$GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$build_run"
jq -e --arg sha "$build_sha" --arg run "$build_url" \
    --arg profile "$PROFILE" --arg source "$image_source" '
        .source_commit == $sha and .run == $run and .profile == $profile
        and .image_source == $source
    ' build-manifest.json >/dev/null
image=$(jq -er '.asset.name | select(test("^[A-Za-z0-9._-]+\\.img\\.xz$"))' build-manifest.json)
digest=$(jq -er '.asset.sha256 | select(test("^[a-f0-9]{64}$"))' build-manifest.json)
test "$(cat "$image.sha256")" = "$digest  $image"
sha256sum -c -- "$image.sha256"

shopt -s nullglob
assets=("./$image" ./*.sha256 ./*.md ./*.json ./*.tsv ./*.txt ./*.dts hardware.yaml versions.lock kernel.config)
if [[ -d hardware ]]; then
    (cd hardware && sha256sum -c ./*.sha256)
    assets+=(./hardware/*)
fi
if [[ -d qt ]]; then
    (cd qt && sha256sum -c SHA256SUMS)
    assets+=(./qt/*.deb ./qt/opi-terminal ./qt/SHA256SUMS ./qt/opi-ctest.log)
fi

tag="v0.1.0-${flavor}.${build_number}.${build_attempt}"
repo_api="repos/$GITHUB_REPOSITORY"
default_sha=$(gh api "$repo_api/git/ref/heads/main" --jq '.object.sha')
release_sha="$build_sha"
if [[ "$build_sha" != "$default_sha" ]]; then
    build_workflows=$(gh api "$repo_api/contents/.github/workflows?ref=$build_sha" --jq 'map([.path, .sha]) | sort')
    default_workflows=$(gh api "$repo_api/contents/.github/workflows?ref=$default_sha" --jq 'map([.path, .sha]) | sort')
    if [[ "$build_workflows" != "$default_workflows" ]]; then
        release_sha="$default_sha"
    fi
fi

jq -n --arg source "$build_sha" --arg release "$release_sha" --arg run "$build_url" \
    --arg publish "$GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$GITHUB_RUN_ID" \
    --arg digest "$digest" \
    '{build_commit: $source, release_tag_commit: $release, build_run: $run,
      publication_run: $publish, image_sha256: $digest}' > release-provenance.json
assets+=(release-provenance.json)
notes=$(mktemp)
trap 'rm -f "$notes"' EXIT
{
    printf 'Firmware build commit [%s](%s/%s/commit/%s)\n\n' \
        "$build_sha" "$GITHUB_SERVER_URL" "$GITHUB_REPOSITORY" "$build_sha"
    printf 'Release tag commit [%s](%s/%s/commit/%s)\n\n' \
        "$release_sha" "$GITHUB_SERVER_URL" "$GITHUB_REPOSITORY" "$release_sha"
    printf '[Original GitHub Actions build](%s)\n\n' "$build_url"
    cat test-report.md
} > "$notes"
gh release create "$tag" --repo "$GITHUB_REPOSITORY" --target "$release_sha" \
    --prerelease --title "Orange Pi 3B ${flavor} ${build_number}" \
    --notes-file "$notes" "${assets[@]}"
