#!/usr/bin/env bash
# Build, sign (optionally), package and (optionally) publish IceCrystal for macOS.
#
# Usage:
#   scripts/release-macos.sh            # build universal + ad-hoc sign + zip + dmg
#   CODESIGN_IDENTITY="Developer ID Application: ..." scripts/release-macos.sh
#   NOTARY_PROFILE=icecrystal scripts/release-macos.sh   # also notarize + staple
#   scripts/release-macos.sh --publish  # also create/update the GitHub release
#
# Requirements for a fully signed/notarized build: an Apple Developer ID
# Application certificate in the keychain and a stored notarytool profile
# (`xcrun notarytool store-credentials <profile> --apple-id ... --team-id ...`).
# Without them the app is ad-hoc signed; users may need to right-click > Open.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP_DIR="$ROOT/app"
BUILD_DIR="$APP_DIR/build-universal"
BUNDLE="$BUILD_DIR/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app"
VERSION="$(tr -d '[:space:]' < "$APP_DIR/VERSION")"
DIST="$ROOT/dist"
PUBLISH=0

for arg in "$@"; do
  case "$arg" in
    --publish) PUBLISH=1 ;;
    *) echo "unknown argument: $arg" >&2; exit 2 ;;
  esac
done

find_cmake() {
  if command -v cmake >/dev/null 2>&1; then
    return
  fi
  for c in /tmp/tools/cmake-3.31.6-macos-universal/CMake.app/Contents/bin \
           /opt/homebrew/bin /usr/local/bin; do
    if [ -x "$c/cmake" ]; then
      export PATH="$c:$PATH"
      return
    fi
  done
  echo "cmake not found (install CMake 3.22+ or add it to PATH)" >&2
  exit 1
}

find_cmake

echo "==> Configuring universal build (arm64 + x86_64)"
cmake -B "$BUILD_DIR" -S "$APP_DIR" -G "Unix Makefiles" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF

echo "==> Building"
cmake --build "$BUILD_DIR" --target TONE3000_Standalone -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "==> Signing"
IDENTITY="${CODESIGN_IDENTITY:-}"
if [ -n "$IDENTITY" ]; then
  codesign --force --deep --options runtime --timestamp \
    --sign "$IDENTITY" "$BUNDLE"
else
  echo "    CODESIGN_IDENTITY not set: ad-hoc signing (not notarizable)"
  codesign --force --deep --sign - "$BUNDLE" || true
fi
codesign --verify --deep --strict --verbose=2 "$BUNDLE" || true

if [ -n "${NOTARY_PROFILE:-}" ] && [ -n "$IDENTITY" ]; then
  echo "==> Notarizing with profile $NOTARY_PROFILE"
  TMP_ZIP="$DIST/IceCrystal-$VERSION-notarize.zip"
  mkdir -p "$DIST"
  ditto -c -k --keepParent "$BUNDLE" "$TMP_ZIP"
  xcrun notarytool submit "$TMP_ZIP" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$BUNDLE"
  rm -f "$TMP_ZIP"
else
  echo "    NOTARY_PROFILE/CODESIGN_IDENTITY not set: skipping notarization"
fi

echo "==> Packaging"
mkdir -p "$DIST"
ZIP="$DIST/IceCrystal-$VERSION-macOS-universal.zip"
DMG="$DIST/IceCrystal-$VERSION-macOS-universal.dmg"
rm -f "$ZIP" "$DMG"
ditto -c -k --keepParent "$BUNDLE" "$ZIP"

STAGE="$(mktemp -d)"
cp -R "$BUNDLE" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
if hdiutil create -volname "IceCrystal $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null 2>&1; then
  echo "    dmg: $DMG"
else
  echo "    hdiutil failed; shipping zip only"
  DMG=""
fi
rm -rf "$STAGE"

echo "Artifacts:"
ls -lh "$ZIP" ${DMG:+"$DMG"}

if [ "$PUBLISH" = "1" ]; then
  TAG="v$VERSION"
  if command -v gh >/dev/null 2>&1; then
    gh release view "$TAG" >/dev/null 2>&1 || \
      gh release create "$TAG" --title "IceCrystal $VERSION" \
        --notes "IceCrystal $VERSION (universal arm64 + x86_64). See CHANGELOG.md." || true
    gh release upload "$TAG" "$ZIP" ${DMG:+"$DMG"} --clobber
  else
    echo "gh CLI not found; upload the artifacts manually to GitHub Releases ($TAG):"
    echo "  $ZIP"
    echo "  $DMG"
  fi
fi

echo "Done."
