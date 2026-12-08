#!/usr/bin/env bash
# Copies the user's TONE3000 presets (and the system factory presets) into
# IceCrystal's app-data folder. Idempotent: existing files are never
# overwritten. Run after installing IceCrystal over a TONE3000 build.
set -euo pipefail

OLD_USER="${TONE3000_DATA_DIR:-$HOME/Library/Application Support/TONE3000}/Presets"
NEW_USER="${ICECRYSTAL_DATA_DIR:-$HOME/Library/Application Support/IceCrystal}/Presets"
OLD_FACTORY="/Library/Application Support/TONE3000/Presets/Factory"

mkdir -p "$NEW_USER" "$NEW_USER/Factory"

copy_missing() {
  local src_dir="$1" dst_dir="$2"
  [ -d "$src_dir" ] || return 0
  find "$src_dir" -maxdepth 1 -name '*.t3kpreset' -print0 |
    while IFS= read -r -d '' src; do
      local dst="$dst_dir/$(basename "$src")"
      if [ ! -e "$dst" ]; then
        cp -p "$src" "$dst"
      fi
    done
}

copy_missing "$OLD_USER" "$NEW_USER"
copy_missing "$OLD_FACTORY" "$NEW_USER/Factory"

echo "IceCrystal presets: $(find "$NEW_USER" -maxdepth 1 -name '*.t3kpreset' | wc -l | tr -d ' ')"
echo "IceCrystal factory: $(find "$NEW_USER/Factory" -maxdepth 1 -name '*.t3kpreset' | wc -l | tr -d ' ')"
echo "Location: $NEW_USER"
