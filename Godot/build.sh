#!/usr/bin/env bash
# Rebuilds the C++ core for Godot. Only needed after changing Source/IronClash/{Core,Presentation}
# or extension/. Fighter .ini edits only need the copy step (./build.sh data).
#   ./build.sh [data|linux|windows|all]     needs scons and g++ / x86_64-w64-mingw32-g++
set -euo pipefail
cd "$(dirname "$0")"
what="${1:-all}"
cp ../Content/Data/Fighters/*.ini data/
cp ../Content/Audio/*.wav audio/
[ "$what" = data ] && exit 0
cpp="${GODOT_CPP:-$PWD/extension/build/godot-cpp}"
if [ ! -d "$cpp" ]; then
	mkdir -p "$cpp"
	curl -sSLf https://codeload.github.com/godotengine/godot-cpp/tar.gz/refs/tags/godot-4.5-stable | tar xz -C "$cpp" --strip-components=1
fi
cd extension
jobs="$(nproc)"
if [ "$what" != windows ]; then scons -j"$jobs" platform=linux godot_cpp="$cpp"; fi
if [ "$what" != linux ]; then scons -j"$jobs" platform=windows use_mingw=yes godot_cpp="$cpp"; fi
