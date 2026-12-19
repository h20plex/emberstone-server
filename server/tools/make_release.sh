#!/bin/bash
# make_release.sh <out folder> [windows php folder]
#   Builds Emberstone Server packages to share, from a clean source copy (that copy is the GPL source in each package).
#   Never puts in game files (lib/, assets/, res/, storage/, APKs), builds, plugins or worlds.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)        # the ninecraft folder
OUT=$1
WINPHP=${2:-}
VER=1.0.1
SRC=$OUT/emberstone-server-$VER-source
rm -rf "$OUT"; mkdir -p "$SRC"

# ---- 1. the source: only what the server is built from ----
copy() { rsync -a --exclude .git --exclude .github --exclude .vscode --exclude 'build*' "$ROOT/$1" "$SRC/"; }
copy ancmp; copy lua; copy zlib
# from Ninecraft: only the Android helpers the server is built from (not the game client: no graphics, audio, game main)
for f in include/ninecraft/android include/ninecraft/patch include/ninecraft/app_platform.h include/ninecraft/gfx/textures.h \
         src/android/android_alloc.c src/android/android_string.c src/android/android_vector.c src/patch/patch_address.c; do
    mkdir -p "$SRC/ninecraft/$(dirname "$f")"; cp -r "$ROOT/ninecraft/$f" "$SRC/ninecraft/$f"
done
cp "$ROOT/LICENSE" "$SRC/ninecraft/LICENSE"   # Ninecraft's MIT licence
mkdir -p "$SRC/stb" "$SRC/cmake"
cp "$ROOT"/stb/*.h "$ROOT"/stb/LICENSE "$SRC/stb/"
cp "$ROOT"/cmake/i686_toolchain.cmake "$ROOT"/cmake/mingw32_toolchain.cmake "$SRC/cmake/"
rsync -a --exclude 'build*' "$ROOT/server" "$SRC/"
cp "$ROOT/server/tools/release-CMakeLists.txt" "$SRC/CMakeLists.txt"
cp "$ROOT/server/LICENSE" "$ROOT/server/README.md" "$SRC/"
rm -rf "$SRC/server/test-plugins"
# no plugins (only our own built-in Lua files) and nothing of the game may be in it
if find "$SRC" \( -iname '*.phar' -o -iname 'plugin.yml' \) | grep -q .; then echo "STOP: a plugin in the source copy"; exit 1; fi
if find "$SRC" \( -iname '*.apk' -o -iname 'libminecraftpe*' -o -path '*/assets/*' -o -path '*/res/*' \) | grep -q .; then
    echo "STOP: game files in the source copy"; exit 1
fi

# ---- 2. build both from that copy ----
(cd "$SRC" && cmake -S . -B "$OUT/b-linux" -DCMAKE_TOOLCHAIN_FILE=cmake/i686_toolchain.cmake -DEMBERSTONE_RELEASE=ON "-DCMAKE_C_FLAGS=-ffile-prefix-map=$SRC=emberstone-server" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > "$OUT/build-linux.log" \
    && cmake --build "$OUT/b-linux" --target emberstone-server -j8 >> "$OUT/build-linux.log")
(cd "$SRC" && cmake -S . -B "$OUT/b-win" -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32_toolchain.cmake -DEMBERSTONE_RELEASE=ON "-DCMAKE_C_FLAGS=-ffile-prefix-map=$SRC=emberstone-server" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > "$OUT/build-win.log" \
    && cmake --build "$OUT/b-win" --target emberstone-server -j8 >> "$OUT/build-win.log")

# ---- 3. the packages ----
pack() {   # pack <folder> <program>
    local P=$OUT/$1
    mkdir -p "$P/plugins"
    cp "$2" "$P/"
    rsync -a "$ROOT/server/php" "$P/"
    cp "$ROOT/server/README.md" "$ROOT/server/LICENSE" "$ROOT/server/CREDITS.md" "$ROOT/server/SAFETY.md" \
       "$ROOT/server/LUA_PLUGINS.md" "$P/"
    cp -r "$ROOT/server/licenses" "$P/"
    mkdir -p "$P/source"
    tar -C "$OUT" -czf "$P/source/emberstone-server-$VER-source.tar.gz" "emberstone-server-$VER-source"
}
pack emberstone-server-$VER-linux "$OUT/b-linux/server/emberstone-server"
strip "$OUT/emberstone-server-$VER-linux/emberstone-server"
pack emberstone-server-$VER-windows "$OUT/b-win/server/emberstone-server.exe"
i686-w64-mingw32-strip "$OUT/emberstone-server-$VER-windows/emberstone-server.exe"
mkdir -p "$OUT/emberstone-server-$VER-windows/bin/php"   # PHP isn't included (size): the php.ini and how to add it
cp "$ROOT/server/windows/php.ini" "$ROOT/server/windows/PUT-PHP-HERE.txt" "$OUT/emberstone-server-$VER-windows/bin/php/"

# ---- 4. zip them ----
(cd "$OUT" && zip -qr emberstone-server-$VER-windows.zip emberstone-server-$VER-windows && tar -czf emberstone-server-$VER-linux.tar.gz emberstone-server-$VER-linux)
# optional: a Windows zip with PHP in it (for sharing where size doesn't matter)
if [ -n "$WINPHP" ]; then
    rm -rf "$OUT/with-php" && mkdir -p "$OUT/with-php" && cp -r "$OUT/emberstone-server-$VER-windows" "$OUT/with-php/"
    cp -r "$WINPHP"/. "$OUT/with-php/emberstone-server-$VER-windows/bin/php/"
    rm -f "$OUT/with-php/emberstone-server-$VER-windows/bin/php/PUT-PHP-HERE.txt"
    (cd "$OUT/with-php" && zip -qr "../emberstone-server-$VER-windows-with-php.zip" emberstone-server-$VER-windows)
fi
echo "done: $OUT"
