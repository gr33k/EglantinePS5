#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cp headless/emuhub_direct_nup.hpp "$scratch/"
sed 's|"/data|"./data|g' headless/nup_after.hpp > "$scratch/nup_after.hpp"
"${CXX:-c++}" -std=c++20 -O1 -Wall -Wextra -Werror -I"$scratch" tools/tests/test_emuhub_after_play.cpp -o "$scratch/test"
(cd "$scratch"; TMPDIR="$scratch" ./test)
