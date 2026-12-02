#!/usr/bin/env bash
# Builds ET-01 E-Paper Tags (et01) for the M5Stack CardputerZero (Debian on a
# Raspberry Pi CM0, arm64) and its .deb, on Linux or WSL with an aarch64 cross
# compiler (sudo apt install g++-aarch64-linux-gnu dpkg-dev, and qemu-user or qemu-user-static):
#
#   cardputerzero/build.sh             build/et01 (static arm64) and
#                                      build/et01-epaper-tags_<version>_arm64.deb, then
#                                      et01 --selftest under qemu-aarch64 (when installed)
#   CXX=g++ cardputerzero/build.sh     build/host/et01 for this PC, then et01 --selftest
#   cardputerzero/build.sh --previews  the host build, then the screens as docs/img/et01-*.png
#                                      and the launcher icon packaging/et01_100.png
#
# lib/eptag is compiled in (its core, the Linux Bluetooth, the simulated tag
# and the eptag command line), so the one static binary is the app and, when
# called as `eptag` or with a command word, the command line. Every source is
# built with -ffp-contract=off: the renderer's arithmetic must not be fused
# (docs/design.md §6.10). The templates in templates/*.eptag are compiled in.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"
lib="$root/lib/eptag"

previews=0
if [ "${1:-}" = "--previews" ]; then
    previews=1
    CXX="${CXX:-g++}"
fi
CXX="${CXX:-aarch64-linux-gnu-g++}"
case "$CXX" in
    aarch64-linux-gnu-g++) STRIP=aarch64-linux-gnu-strip; arch=arm64 ;;
    *)                     STRIP=strip; arch=host ;;
esac
out="$here/build"
[ "$arch" = host ] && out="$here/build/host"
# The working copy may have CRLF line ends (Windows checkout)
version="$(tr -d '\r' < "$lib/include/eptag/version.h" | sed -n 's/^#define EPTAG_VERSION "\(.*\)"/\1/p')"
mkdir -p "$out/obj" "$out/gen"

# ---------------------------------------------------------------- templates
# Each templates/<name>.eptag as {"<name>", R"eptag(<json>)eptag"},
inc="$out/gen/templates.inc"
tmp="$inc.tmp"
: > "$tmp"
for f in "$root"/templates/*.eptag; do
    name="$(basename "$f" .eptag)"
    if grep -q ')eptag"' "$f"; then echo "template $f contains the raw-string end marker" >&2; exit 1; fi
    printf '{"%s", R"eptag(' "$name" >> "$tmp"
    tr -d '\r' < "$f" >> "$tmp"
    printf ')eptag"},\n' >> "$tmp"
done
if ! cmp -s "$tmp" "$inc"; then mv "$tmp" "$inc"; else rm -f "$tmp"; fi

# ---------------------------------------------------------------- compile
FLAGS=(-std=c++14 -O2 -Wall -Wextra -ffp-contract=off -DET01_VERSION="\"$version\"")
INCLUDES=(-I"$lib/include" -I"$lib/linux" -I"$lib/tools" -I"$here/src" -I"$out/gen")
SOURCES=("$lib"/src/*.cpp "$lib"/linux/att.cpp "$lib"/linux/att_sim.cpp "$lib"/linux/mgmt.cpp
         "$lib"/linux/ble_linux.cpp "$lib"/tools/cli.cpp "$here"/src/*.cpp)

# Objects are rebuilt when the source, any header or the flags are newer
stamp="$CXX ${FLAGS[*]}"
if [ ! -f "$out/obj/.flags" ] || [ "$(cat "$out/obj/.flags")" != "$stamp" ]; then
    rm -f "$out"/obj/*.o
    echo "$stamp" > "$out/obj/.flags"
fi
newest_header="$(find "$lib/include" "$lib/linux" "$lib/tools" "$lib/src" "$here/src" "$out/gen" \
                  \( -name '*.h' -o -name '*.hpp' -o -name '*.inc' \) -print0 | xargs -0 ls -t | head -n 1)"
echo "ET-01 et01 $version for the CardputerZero ($arch), with $CXX"
objs=()
pids=()
for src in "${SOURCES[@]}"; do
    rel="${src#"$root"/}"
    obj="$out/obj/$(echo "$rel" | tr '/' '_' | sed 's/\.cpp$/.o/')"
    objs+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ "$newest_header" -nt "$obj" ]; then
        echo "  $rel"
        "$CXX" "${FLAGS[@]}" "${INCLUDES[@]}" -c "$src" -o "$obj" &
        pids+=($!)
        # at most nproc compilers at once
        if [ "${#pids[@]}" -ge "$(nproc)" ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
    fi
done
for p in "${pids[@]}"; do wait "$p"; done
"$CXX" "${objs[@]}" -static -pthread -o "$out/et01"
[ "$arch" = arm64 ] && "$STRIP" "$out/et01"
echo "built $out/et01 ($(stat -c %s "$out/et01") bytes)"

# ---------------------------------------------------------------- tests
run=("$out/et01")
if [ "$arch" = arm64 ]; then
    # qemu-user-static (older Ubuntu) or qemu-user (newer: its qemu-aarch64 runs the static binary too)
    qemu="$(command -v qemu-aarch64-static || command -v qemu-aarch64 || true)"
    if [ -n "$qemu" ]; then run=("$qemu" "$out/et01")
    elif [ -n "${CI:-}" ]; then echo "qemu-aarch64 not found: CI must run the arm64 self-test" >&2; exit 1
    else run=(); echo "(qemu-aarch64 not found: the arm64 self-test is skipped)"; fi
fi
if [ "${#run[@]}" -gt 0 ]; then
    work="$(mktemp -d)"
    echo "self-test: ${run[*]} --selftest"
    (cd "$work" && "${run[@]}" --selftest)
    # The same binary as the eptag command (a symlink named eptag, as the package installs it)
    ln -s "$out/et01" "$work/eptag"
    if [ "$arch" = arm64 ]; then eptag=("$qemu" "$work/eptag"); else eptag=("$work/eptag"); fi
    echo "eptag through the et01 binary: render and a simulated send"
    XDG_CONFIG_HOME="$work/config" "${eptag[@]}" render --tag NEMR92129491 --design "$root/templates/status.eptag" \
        --set percent=80 --preview "$work/s.png" > /dev/null
    XDG_CONFIG_HOME="$work/config" "${run[@]}" --simulate send --tag NEMR92943940 --test --preview "$work/t.png" > /dev/null
    test -s "$work/s.png" && test -s "$work/t.png" && test -s "$work/config/et01/tags.conf"
    rm -rf "$work"
    echo "eptag checks passed"
fi

if [ "$previews" = 1 ]; then
    "$out/et01" --previews "$root/docs/img" --icon "$here/packaging/et01_100.png"
    exit 0
fi
[ "$arch" = host ] && exit 0

# ---------------------------------------------------------------- the .deb
# The binary, the launcher entry and its icon under the launcher's root
# (/usr/share/APPLaunch), /usr/bin/eptag as a link to the binary, and a
# postinst that gives it the Bluetooth capabilities (dpkg does not keep file
# capabilities). Staged in a Linux temp directory: dpkg-deb refuses the 777
# permissions of a Windows drive under WSL.
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
pkg="$stage/deb"
app="$pkg/usr/share/APPLaunch"
doc="$pkg/usr/share/doc/et01-epaper-tags"
mkdir -p "$pkg/DEBIAN" "$app/bin" "$app/applications" "$app/share/images" "$pkg/usr/bin" "$doc"
install -m 0755 "$out/et01" "$app/bin/et01"
ln -s /usr/share/APPLaunch/bin/et01 "$pkg/usr/bin/eptag"
tr -d '\r' < "$here/packaging/et01.desktop" > "$app/applications/et01.desktop"
chmod 0644 "$app/applications/et01.desktop"
install -m 0644 "$here/packaging/et01_100.png" "$app/share/images/et01_100.png"
tr -d '\r' < "$here/packaging/copyright" > "$doc/copyright"
# The OFL's full text (the same for both fonts) as the OFL-1.1 License paragraph
{
    printf '\nLicense: OFL-1.1\n'
    tr -d '\r' < "$root/fonts/OFL-Barlow.txt" | sed -n '/^SIL OPEN FONT LICENSE/,$p' | sed -e 's/^[[:space:]]*$/./' -e 's/^/ /'
} >> "$doc/copyright"
chmod 0644 "$doc/copyright"
tr -d '\r' < "$here/packaging/postinst" > "$pkg/DEBIAN/postinst"
chmod 0755 "$pkg/DEBIAN/postinst"
tr -d '\r' < "$here/packaging/control" | sed "s/@VERSION@/$version/" > "$pkg/DEBIAN/control"
deb="$out/et01-epaper-tags_${version}_arm64.deb"
dpkg-deb --build --root-owner-group "$pkg" "$deb" > /dev/null
ls -l "$out/et01" "$deb"
dpkg-deb --contents "$deb"
