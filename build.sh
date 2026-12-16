#!/bin/sh
# Builds the Linux library for PengVIn and puts the folder to copy into its mods folder in dist/.
set -eu
cd "$(dirname "$0")"
out=dist/Overkill
mkdir -p "$out"
"${CXX:-g++}" -std=c++20 -O2 -Wall -fPIC -shared -fvisibility=hidden -fvisibility-inlines-hidden \
    -Wl,-z,defs,-z,now,-z,relro -Iinclude overkill_pengvin.cpp -o "$out/libOverkill.so"
cp mod.toml overkill.ini README.md LICENSE CREDITS.md "$out"
cp -r LICENSES "$out"
sha256sum "$out/libOverkill.so"
