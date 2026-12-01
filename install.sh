#!/usr/bin/env bash
# Optional ref: ./install.sh <branch|tag|commit>. No PATH or shell-file changes.
set -euo pipefail
for tool in git docker mktemp mkdir mv cp chmod rm rmdir; do
  command -v "$tool" >/dev/null || { echo "Missing required command: $tool" >&2; exit 1; }
done
docker info >/dev/null
[[ $# -le 1 ]] || { echo "Usage: $0 [git-ref]" >&2; exit 1; }
ref=${1:-master}
[[ -n "$ref" && "$ref" != -* ]] || { echo "Invalid Git ref" >&2; exit 1; }
# Overrides permit isolated qualification without publishing uncommitted source.
source_url=${GLOVER_SOURCE_URL:-https://github.com/WestiferRobin/glover-api.git}
repository=${GLOVER_IMAGE_REPOSITORY:-glover-api}
case "$source_url" in https://*|/*) ;; *) echo 'Source must use HTTPS or an explicit local fixture path' >&2; exit 1;; esac
base="${XDG_DATA_HOME:-$HOME/.local/share}/glover-api"
mkdir -p "$base"
lock="$base/.install-lock"
mkdir "$lock" 2>/dev/null || { echo "Installation already locked: $lock" >&2; exit 1; }
stage= pending= old_alias= alias_changed=false complete=false
cleanup() {
  status=$?
  if [[ "$complete" != true && "$alias_changed" == true ]]; then
    if [[ -n "$old_alias" ]]; then docker image tag "$old_alias" "$repository:local" || status=1
    else docker image rm "$repository:local" >/dev/null 2>&1 || true; fi
  fi
  [[ -z "$pending" ]] || docker image rm "$pending" >/dev/null 2>&1 || true
  [[ -z "$stage" ]] || rm -rf -- "$stage"
  rmdir "$lock" || status=1
  exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
stage=$(mktemp -d "$base/.install.XXXXXX")
pending="$repository:install-${stage##*.}"
git init -q "$stage/source"
git -C "$stage/source" remote add origin "$source_url"
git -C "$stage/source" fetch --depth=1 origin "$ref"
git -C "$stage/source" checkout -q --detach FETCH_HEAD
sha=$(git -C "$stage/source" rev-parse HEAD)
release="$base/source-$sha"
for file in Dockerfile .dockerignore launcher.sh; do
  [[ -f "$stage/source/$file" ]] || { echo "Requested revision lacks $file" >&2; exit 1; }
done
if [[ -e "$release" || -L "$release" ]]; then
  [[ -d "$release/.git" && ! -L "$release" ]] &&
    [[ $(git -C "$release" rev-parse HEAD) == "$sha" ]] &&
    source_status=$(git -C "$release" status --porcelain --untracked-files=all) &&
    [[ -z "$source_status" ]] || {
      echo "Existing source is incomplete or modified; inspect it before reinstalling: $release" >&2; exit 1;
    }
fi
docker build --tag "$pending" "$stage/source"
[[ -d "$release" ]] || mv "$stage/source" "$release"
cp "$release/launcher.sh" "$stage/launcher.sh"
chmod 755 "$stage/launcher.sh"
[[ ! -d "$base/launcher.sh" ]] || { echo 'Installed launcher path is a directory' >&2; exit 1; }
docker image tag "$pending" "$repository:$sha"
old_alias=$(docker image inspect --format '{{.Id}}' "$repository:local" 2>/dev/null || true)
alias_changed=true
docker image tag "$pending" "$repository:local"
mv -f "$stage/launcher.sh" "$base/launcher.sh"
complete=true
printf 'Installed revision: %s\nSource: %s\nImage: %s\nLauncher: %s/launcher.sh\n' "$sha" "$release" "$repository:$sha" "$base"
printf 'Run: cd "%s" && GLOVER_IMAGE="%s:local" ./launcher.sh\n' "$base" "$repository"
echo 'Running containers were not changed. Stop the old container before launching an upgrade.'
