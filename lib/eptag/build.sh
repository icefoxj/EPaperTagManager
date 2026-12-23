#!/usr/bin/env bash
# Builds and tests lib/eptag.
#
#   lib/eptag/build.sh           host (Linux / WSL): the tests (run), eptag and
#                                print_status for the host, eptag for arm64
#                                (static, the CardputerZero) and a qemu smoke test
#   lib/eptag/build.sh --mingw   Windows, from Git Bash: the portable core and its
#                                tests with MinGW (gcc 6.3, C++14); no Linux sockets
#
# Every renderer build uses -ffp-contract=off: a fused multiply-add rounds
# differently from the C# renderer (docs/design.md §6.10).
#
# Environment: CXX (host compiler, g++), ARM_CXX (aarch64-linux-gnu-g++),
# MINGW_CXX (/c/mingw/bin/g++). Objects go to lib/eptag/build/<target>/.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
MODE="${1:-host}"

FLAGS=(-std=c++14 -O2 -Wall -Wextra -ffp-contract=off)
INCLUDES=(-Iinclude -Ilinux -Itools)
CORE=(src/advert.cpp src/base64.cpp src/client.cpp src/design.cpp src/encode.cpp src/font.cpp src/image.cpp
      src/imageio.cpp src/json.cpp src/profile.cpp src/protocol.cpp src/registry.cpp src/render.cpp src/sim.cpp)
PORTABLE_BLE=(linux/att.cpp linux/att_sim.cpp linux/mgmt.cpp)
LINUX_BLE=(linux/ble_linux.cpp)
TESTS=(test/tests.cpp test/test_ble.cpp test/test_codec.cpp test/test_fixtures.cpp test/test_registry.cpp
       test/test_render.cpp test/test_upload.cpp test/test_xte.cpp test/test_yellow.cpp)
TOOL=(tools/cli.cpp)

# Compiles each source to build/<target>/<name>.o when the source or any
# header is newer than the object; prints the object paths
compile(){
    local cxx="$1" out="$2"
    shift 2
    mkdir -p "$out"
    # other compiler or flags: start the target again
    local stamp="$cxx ${FLAGS[*]} ${EXTRA[*]}"
    if [[ ! -f "$out/.flags" || "$(cat "$out/.flags")" != "$stamp" ]]; then
        rm -f "$out"/*.o
        echo "$stamp" > "$out/.flags"
    fi
    local newest_header
    newest_header=$(find include linux tools test src -name '*.h' -o -name '*.inc' | xargs ls -t | head -n 1)
    local objs=()
    for src in "$@"; do
        local obj="$out/$(echo "$src" | tr '/' '_' | sed 's/\.cpp$/.o/')"
        if [[ ! -f "$obj" || "$src" -nt "$obj" || "$newest_header" -nt "$obj" ]]; then
            echo "  $cxx $src" >&2
            "$cxx" "${FLAGS[@]}" "${EXTRA[@]}" "${INCLUDES[@]}" -c "$src" -o "$obj"
        fi
        objs+=("$obj")
    done
    echo "${objs[@]}"
}

if [[ "$MODE" == "--mingw" ]]; then
    CXX="${MINGW_CXX:-/c/mingw/bin/g++}"
    ROOT_WIN="$(cd ../.. && pwd -W 2>/dev/null || pwd)"
    EXTRA=(-DEPTAG_ROOT="\"$ROOT_WIN\"")
    # 32-bit x86 (MinGW.org is i686) computes doubles on the x87 stack with
    # 80-bit intermediates unless told to use SSE2: the text edges then differ
    # from the C# renderer by a few pixels. SSE2 gives plain IEEE doubles.
    if [[ "$("$CXX" -dumpmachine)" == *mingw32* || "$("$CXX" -dumpmachine)" == i?86* ]]; then
        EXTRA+=(-msse2 -mfpmath=sse)
    fi
    echo "MinGW: $("$CXX" --version | head -n 1)"
    read -r -a OBJS <<< "$(compile "$CXX" build/mingw "${CORE[@]}" "${PORTABLE_BLE[@]}" "${TESTS[@]}")"
    "$CXX" "${OBJS[@]}" -o build/mingw/eptag_tests.exe
    echo "running build/mingw/eptag_tests.exe"
    (cd build/mingw && ./eptag_tests.exe)
    exit $?
fi

# ---------------------------------------------------------------- host
CXX="${CXX:-g++}"
ARM_CXX="${ARM_CXX:-aarch64-linux-gnu-g++}"
ROOT="$(cd ../.. && pwd)"

echo "host: $("$CXX" --version | head -n 1)"
EXTRA=(-DEPTAG_ROOT="\"$ROOT\"")
read -r -a TOBJS <<< "$(compile "$CXX" build/host-test "${CORE[@]}" "${PORTABLE_BLE[@]}" "${TESTS[@]}")"
"$CXX" "${TOBJS[@]}" -o build/host-test/eptag_tests
echo "running build/host-test/eptag_tests"
(cd build/host-test && ./eptag_tests)

EXTRA=()
read -r -a HOBJS <<< "$(compile "$CXX" build/host "${CORE[@]}" "${PORTABLE_BLE[@]}" "${LINUX_BLE[@]}" "${TOOL[@]}" \
                         tools/main.cpp examples/print_status.cpp)"
CORE_OBJS=()
for o in "${HOBJS[@]}"; do
    case "$o" in *tools_main.o|*examples_print_status.o) ;; *) CORE_OBJS+=("$o") ;; esac
done
"$CXX" "${CORE_OBJS[@]}" build/host/tools_main.o -s -o build/host/eptag
"$CXX" "${CORE_OBJS[@]}" build/host/examples_print_status.o -s -o build/host/print_status
echo "built build/host/eptag ($(stat -c %s build/host/eptag) bytes), build/host/print_status"
SMOKE="$(mktemp -d)"
echo "example: print_status --simulate (a status card through the simulated tag)"
XDG_CONFIG_HOME="$SMOKE" build/host/print_status --tag NEMR92943940 --template ../../templates/status.eptag \
    --simulate --preview "$SMOKE/status.png" state=PRINTING percent=63 eta=15:10
test -s "$SMOKE/status.png"
rm -rf "$SMOKE"

if command -v "$ARM_CXX" > /dev/null; then
    echo "arm64: $("$ARM_CXX" --version | head -n 1)"
    read -r -a AOBJS <<< "$(compile "$ARM_CXX" build/arm64 "${CORE[@]}" "${PORTABLE_BLE[@]}" "${LINUX_BLE[@]}" \
                             "${TOOL[@]}" tools/main.cpp)"
    "$ARM_CXX" "${AOBJS[@]}" -static -s -o build/arm64/eptag
    echo "built build/arm64/eptag ($(stat -c %s build/arm64/eptag) bytes, static)"
    # qemu-user-static (older Ubuntu) or qemu-user (newer: its qemu-aarch64 runs the static binaries too)
    QEMU="$(command -v qemu-aarch64-static || command -v qemu-aarch64 || true)"
    if [ -z "$QEMU" ] && [ -n "${CI:-}" ]; then echo "qemu-aarch64 not found: CI must run the arm64 tests" >&2; exit 1; fi
    if [ -n "$QEMU" ]; then
        # The tests on arm64 too: the renderer must not fuse multiply-adds there
        EXTRA=(-DEPTAG_ROOT="\"$ROOT\"")
        read -r -a ATOBJS <<< "$(compile "$ARM_CXX" build/arm64-test "${CORE[@]}" "${PORTABLE_BLE[@]}" "${TESTS[@]}")"
        "$ARM_CXX" "${ATOBJS[@]}" -static -o build/arm64-test/eptag_tests
        echo "running build/arm64-test/eptag_tests (qemu: $QEMU)"
        (cd build/arm64-test && "$QEMU" ./eptag_tests)
        EXTRA=()
        SMOKE="$(mktemp -d)"
        echo "smoke test (qemu): eptag --simulate send --tag NEMR92943940 --test --preview ..."
        XDG_CONFIG_HOME="$SMOKE" "$QEMU" build/arm64/eptag --simulate send --tag NEMR92943940 --test \
            --no-send --preview "$SMOKE/t0.png"
        XDG_CONFIG_HOME="$SMOKE" "$QEMU" build/arm64/eptag --simulate send --tag NEMR92943940 --test \
            --preview "$SMOKE/t.png"
        XDG_CONFIG_HOME="$SMOKE" "$QEMU" build/arm64/eptag render --tag NEMR92129491 \
            --design ../../templates/status.eptag --set percent=80 --preview "$SMOKE/s.png"
        test -s "$SMOKE/t.png" && test -s "$SMOKE/s.png" && test -s "$SMOKE/et01/tags.conf"
        echo "smoke test passed"
        rm -rf "$SMOKE"
    fi
else
    echo "($ARM_CXX not found: no arm64 build)"
fi
