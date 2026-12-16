#!/usr/bin/env bash
# Called only inside run.sh's isolated mount and network namespaces.
set -euo pipefail
umask 077
test "$(id -u)" = 0
test "$(readlink /proc/self/ns/mnt)" != "$(readlink /proc/1/ns/mnt)"
test "$(readlink /proc/self/ns/net)" != "$(readlink /proc/1/ns/net)"
test "$(dirname "$HOME")" = "$HELWORKS_SWEET_TEMP"
ip link set lo up
mount -t tmpfs -o size=1536m,mode=0700,nosuid,nodev tmpfs "$HOME"
mkdir -m 700 "$TMPDIR" "$HOME/bin" "$HOME/config" "$HOME/data" "$HOME/cache" "$HOME/run" "$HOME/emu"
mount --bind "$TMPDIR" /tmp
mkdir -m 1777 /tmp/.X11-unix
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data" XDG_CACHE_HOME="$HOME/cache"
export XDG_RUNTIME_DIR="$HOME/run" EMUCAP_EMU_HOME="$HOME/emu"
export XAUTHORITY="$HOME/xauth" DISPLAY=:97
dep=$HELWORKS_X_DEPS
loader=$dep/ld-linux-x86-64.so.2
printf '%s\n' '#!/bin/sh' 'd=$HELWORKS_X_DEPS' \
  'exec "$d/ld-linux-x86-64.so.2" --library-path "$d" "$d/xkbcomp" "$@"' >"$HOME/bin/xkbcomp"
chmod 700 "$HOME/bin/xkbcomp"
# Xvfb has an absolute xkbcomp path. Overlay only inside this private namespace.
mount -t overlay overlay -o "ro,lowerdir=$HOME/bin:/usr/bin" /usr/bin
test -x /usr/bin/xkbcomp
touch "$XAUTHORITY"
printf 'add %s MIT-MAGIC-COOKIE-1 %s\n' "$DISPLAY" "$(mcookie)" | xauth -q -f "$XAUTHORITY" source -
mkdir "$HOME/ps2" "$HOME/ps2/deps"
# Read each archive across the Windows mount once. Verify and extract that same private copy.
for bundle in pinned.tgz deps2.tgz; do
    dd if="$HELWORKS_PS2_BASE/$bundle" of="$TMPDIR/$bundle" bs=4M status=none
done
(cd "$TMPDIR" && sha256sum --quiet -c "$HELWORKS_PS2_RUNTIME/archives.sha256")
tar xzf "$TMPDIR/pinned.tgz" --no-same-owner -C "$HOME/ps2"
tar xzf "$TMPDIR/deps2.tgz" --no-same-owner -C "$HOME/ps2/deps"
base=$HOME/ps2
d=$base/deps
firmware=$HELWORKS_PS2_BASE/../../rot/pcsx2/bios/SCPH-70012_BIOS_V12_USA_200.bin
cp "$firmware" "$base/bios.bin"
echo "6d23d001daf2a0fa8b381a5d49f51753c36e3622d0f04be46af1a0c548be4744  $base/bios.bin" | sha256sum --quiet -c -
export EMUCAP_MCP_BIN="$base/emucap-mcp"
export EMUCAP_REPO_ROOT="$base/frame-native-3/repo"
export EMUCAP_PCSX2_BIN="$base/frame-native-3/pcsx2-qt"
export EMUCAP_PCSX2_BRIDGE_BIN="$base/emucap-pcsx2-bridge"
export EMUCAP_PCSX2_BIOS="$base/bios.bin"
export QT_QPA_PLATFORM=xcb QT_PLUGIN_PATH="$d/plugins"
export LIBGL_DRIVERS_PATH="$d" MESA_LOADER_DRIVER_OVERRIDE=swrast
export ALSA_CONFIG_PATH=/dev/null
if test -d /dev/snd; then
    mount -t tmpfs -o size=4k,mode=000,nodev,nosuid,noexec tmpfs /dev/snd
fi
# Resolve the matching Ubuntu loader and Qt libraries only in this private mount namespace.
lib=/usr/lib/x86_64-linux-gnu
mount -t overlay overlay -o "ro,lowerdir=$d:$lib" "$lib"
for exe in "$EMUCAP_PCSX2_BIN" "$EMUCAP_MCP_BIN" "$EMUCAP_PCSX2_BRIDGE_BIN" "$d/plugins/platforms/libqxcb.so"; do
    "$d/ld-linux-x86-64.so.2" --library-path "$d" --list "$exe" >/dev/null
done
if [[ $1 == --check ]]; then echo "PS2 libraries ready"; exit 0; fi
shift
"$loader" --library-path "$dep" "$dep/Xvfb" "$DISPLAY" -screen 0 2200x1000x24 -nolisten tcp \
    -auth "$XAUTHORITY" -noreset >"$HOME/xvfb.log" 2>&1 &
xp=$!
export HELWORKS_XVFB_PID=$xp
trap 'kill "$xp" 2>/dev/null || true; wait "$xp" 2>/dev/null || true' EXIT
for ((i=0; i<200; i++)); do
    if [[ -S /tmp/.X11-unix/X97 ]]; then break; fi
    kill -0 "$xp" 2>/dev/null || { cat "$HOME/xvfb.log" >&2; exit 1; }
    sleep .05
done
[[ -S /tmp/.X11-unix/X97 ]] && kill -0 "$xp" || { cat "$HOME/xvfb.log" >&2; exit 1; }
LD_LIBRARY_PATH="$d" python3 -B "$@"
