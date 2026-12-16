#!/usr/bin/env bash
# Run from helworks-emu on the Linux Timeline host.
# bash /path/to/tuning/build/build.sh
set -euo pipefail
tuning=$(realpath "$(dirname "$0")/..")
adapter=$(realpath -e emucap/adapters/pcsx2)
timeline=$(realpath -e "${FRAME_NATIVE_ROOT:-$HOME/dev/helworks/builds/demodisc/ps2/pause-20261214/frame-native-3}")
lock=$timeline/repo/adapters/pcsx2/upstream.lock
base=$(realpath -e "$adapter/work/pcsx2")
deps=$(realpath -e build/pcsx2-deps)
out=$PWD/builds/helengine-ps2/ps2/harness/tuning
src=$out/src
host=$out/host
image=emucap-ps2-xbox:v1
build=build-emucap
cache=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$base/$build/CMakeCache.txt")
[[ "$cache" = "$base" && "$deps" != / ]]
mkdir -p "$out"
[[ "$(realpath "$out")" = "$out" && ! -L "$src" && ! -L "$host" ]]
exec 9>"$out/build.lock"
flock -n 9
printf '%s  %s\n' \
    db201fd284e0a73ae87654ed898b756c8218fba89589775507d20da15151fa5f "$base/$build/bin/pcsx2-qt" \
    487200cac9b119ff82e7810fb784776159e13f0c4049ec54e67dec9c02af97c1 "$timeline/change.patch" | sha256sum -c -
grep -qx 'PCSX2_PATCHSET_SHA256=71ab94d9e1fd5a1220249a20bff7dfafd84aa7ea2ab05afaa563c891c7b015d3' "$lock"
python3 -B - "$lock" "$timeline/emucap-pcsx2-build.json" <<'PY'
import json
import pathlib
import sys

lock = dict(line.split("=", 1) for line in pathlib.Path(sys.argv[1]).read_text().splitlines()
            if line.startswith("PCSX2_"))
metadata = json.loads(pathlib.Path(sys.argv[2]).read_text())
for field in ("repo", "commit", "patches_repo", "patches_commit", "patches_tree",
              "patches_archive_sha256", "host_api", "patchset_sha256"):
    if str(metadata[field.replace("repo", "upstream")]) != lock["PCSX2_" + field.upper()]:
        raise SystemExit(f"Incompatible PCSX2 metadata for {field}")
PY
cd "$tuning"
sha256sum {clocks,trace,ram,media}/{apply.py,*.h} > "$out/inputs.sha256"
if [[ ! -e "$src" ]]; then
    cp -a --reflink=auto "$base" "$src"
    sha256sum "$base/$build/bin/pcsx2-qt" > "$src/.helworks-baseline"
fi
sha256sum -c "$src/.helworks-baseline"
# Restore only the script-owned core sources, keeping the private Ninja cache.
# Current mtimes on changed files ensure reverting a patch also rebuilds it.
[[ "$(realpath "$src/pcsx2")" = "$src/pcsx2" ]]
rsync -rcl --delete "$base/pcsx2/" "$src/pcsx2/"
# Reproduce the Timeline's VSync counter and PINE resume before hardware tuning.
git -C "$src" apply "$timeline/change.patch"
cmp "$src/pcsx2/Counters.cpp" "$timeline/Counters.cpp"
cmp "$src/pcsx2/PINE.cpp" "$timeline/PINE.cpp"
for module in clocks trace ram media; do
    python3 -B "$module/apply.py" "$src"
done
docker image inspect --format '{{.Id}}' "$image" > "$out/image.id"
docker run --rm --network none --user "$(id -u):$(id -g)" -e LANG=C.UTF-8 \
    -v "$src:$cache" -v "$deps:$deps:ro" -w "$cache" "$image" \
    ninja -C "$build" -j"${JOBS:-10}" pcsx2-qt 2>&1 | tee "$out/build.log"
sha256sum -c "$out/inputs.sha256"
mkdir -p "$host"
cp -a "$src/$build/bin"/{resources,translations} "$host/"
cp "$timeline"/{change.patch,emucap-pcsx2-build.json} "$lock" "$host/"
cp "$out/inputs.sha256" "$host/patches.sha256"
cp "$out/image.id" "$host/"
cd "$host"
install -m755 "$src/$build/bin/pcsx2-qt" pcsx2-qt
ldd ./pcsx2-qt > dependencies.txt
if grep 'not found' dependencies.txt; then exit 1; fi
find resources translations -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > assets.sha256
sha256sum pcsx2-qt emucap-pcsx2-build.json upstream.lock change.patch patches.sha256 image.id assets.sha256 > package.sha256
