#!/usr/bin/env bash
# Prepare an isolated candidate from a full commit, never a moving branch.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $# == 3 ]] || { echo "usage: $0 OLD_UPSTREAM_SHA NEW_UPSTREAM_SHA NEW_DIRECTORY" >&2; exit 2; }
base=$1
target=$2
out=$3
for c in "$base" "$target";do
 [[ "$c" =~ ^[0-9a-f]{40}$ && "$(git rev-parse --verify --end-of-options "$c^{commit}")" == "$c" ]]
done
git merge-base --is-ancestor "$base" HEAD
test -z "$(git status --porcelain --untracked-files=normal)"
tip=$(git rev-parse HEAD)
mkdir -- "$out"
out=$(cd "$out" && pwd -P)
git diff --binary --no-renames "$base" "$tip" > "$out/integration.patch"
git diff --name-only --no-renames "$base" "$tip" > "$out/paths"
test -s "$out/paths"
git clone -q --shared --no-checkout . "$out/tree"
cd "$out/tree"
git checkout -q --detach "$target"
git apply --index --3way ../integration.patch
git diff --cached --check
git diff --cached --name-only --no-renames "$target" > ../actual
diff -u ../paths ../actual
bash tools/check-emuhub-provider.sh
printf 'base=%s\nsource=%s\ntarget=%s\ntree=%s\n' "$base" "$tip" "$target" "$(git write-tree)" > ../PASS
cat ../PASS
