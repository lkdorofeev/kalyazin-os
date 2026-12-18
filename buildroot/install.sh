#!/bin/sh
# Buildroot post-build hook. Bring in only explicit ARM outputs and the
# two generated RLE wallpapers. Modules and firmware are supplied separately.
set -eu
target=${1:?target directory required}
: "${TARGET_DIR:?run via Buildroot}"
[ "$target" = "$TARGET_DIR" ] && [ "$target" != / ] || exit 2
: "${HOST_DIR:?missing Buildroot host tools}"
: "${BUILD_DIR:?missing Buildroot build directory}"
root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
out="$BUILD_DIR/kalyazin"
make -C "$root" CROSS="$HOST_DIR/bin/arm-linux-" OUT="$out" desktop services
install -d "$target/usr/bin" "$target/usr/sbin" "$target/usr/share/smartbook"
for app in smartshell desktop-session; do
    install -m 0755 "$out/$app" "$target/usr/bin/$app"
done
install -m 0755 "$out/smart-gauge" "$target/usr/sbin/smart-gauge"
for art in rt64 rt64-rev2; do
    install -m 0644 "$out/$art.rle" "$target/usr/share/smartbook/$art.rle"
done
# Keep the base image independent of any external game media.
if [ -n "${KALYAZIN_GAME_DIR:-}" ]; then
    for app in mineclonia voxel_engine; do
        install -m 0755 "$KALYAZIN_GAME_DIR/$app" "$target/usr/bin/$app"
    done
fi
