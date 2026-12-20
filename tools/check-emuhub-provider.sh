#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash tools/check-emuhub-direct-nup.sh
bash tools/check-emuhub-after-play.sh
for check in hud game-capture-shutdown load-failure;do
 python3 -B tools/check-"$check".py
done
bash tools/check-emuhub-navigation.sh
