#!/bin/bash
# Build the NULD fork of Neutrino (base: ps2max32/neutrino v1.9.0-beta5) into dist/neutrino/.
# This base is built with ps2max's LLVM, so this runs in ps2max's container (as release.yml does):
#   docker run --rm -v "$PWD:/nuld" ghcr.io/ps2max32/ps2max:llvm-c8583461439e bash /nuld/tools/build_neutrino.sh
#
# Rebuilt: the loader (neutrino.elf: -igr / -igroff / -igrexit / -igrmenu / -ra options), modules/ee_core.elf (In
# Game Reset, in-game menu, achievements telemetry: third_party/neutrino-igr), modules/raagent.irx (phase 16b) and
# modules/cdvdman_emu.irx (reads ZSO images). Every other module stays the official release's.
set -e
REPO="$(cd "$(dirname "$0")/.." && pwd)"
FORK="$REPO/third_party/neutrino-igr"
WORK="${WORK:-$HOME/orbit-build}"
OUT="$WORK/out"
BASE=v1.9.0-beta5
mkdir -p "$WORK"
cd "$WORK"
[ -d neutrino-1.9 ] || git clone -q https://github.com/ps2max32/neutrino.git neutrino-1.9
cd neutrino-1.9
git checkout -q -- . && git checkout -q "$BASE" && git clean -qfd
fetch-deps ps2max.deps # the container's: maxsdk and picolibc, at the commits this base names
cp "$FORK/igr.c" "$FORK/menu.c" "$FORK/ra.c" "$FORK/sys.c" ee/ee_core/src/
cp "$REPO/src/zso.c" "$REPO/src/zso.h" "$FORK/img.c" ee/loader/src/ # ZSO: patch_neutrino.py step 7
cp "$REPO/src/zso.c" "$REPO/src/zso.h" iop/cdvdman_emu/src/
if [ "${MENU_TEST:-0}" = 1 ]; then # PCSX2 only: the menu guesses Black's frame (no data breakpoints there)
    sed -i 's/^#define MENU_TEST 0$/#define MENU_TEST 1/' ee/ee_core/src/menu.c
fi
cp "$FORK/igr.h" "$FORK/sys.h" "$FORK/padpatterns.h" ee/ee_core/include/
cp "$FORK/raagent/ra_snap.h" "$FORK/raagent/ra_watch.h" common/include/ # xeRAbora's protocol: loader, ee_core, agent
cp -r "$FORK/raagent" "$FORK/resetspu" iop/
python3 "$FORK/patch_neutrino.py"
build() { # <dir> [make's arguments]
    local log
    log="$WORK/$(basename "$1").log"
    make -C "$1" OUT="$OUT" "${@:2}" > "$log" 2>&1 || { tail -40 "$log"; exit 1; }
}
build iop/smap "$OUT/ilb/ps2sdk.rsp" # ps2sdk's import libraries, once for the three modules
build iop/resetspu
build iop/raagent
build iop/cdvdman_emu
build iop/smap
cat > ee/ee_core/src/resetspu_irx.S <<EOF # the IGR's SPU2 reset, embedded in ee_core
    .section .rodata.resetspu_irx, "a"
    .globl resetspu_irx, size_resetspu_irx
    .balign 16
resetspu_irx:
    .incbin "$OUT/irx/resetspu.irx"
resetspu_irx_end:
    .balign 4
size_resetspu_irx:
    .word resetspu_irx_end - resetspu_irx
EOF
build ee/ee_core
grep -E ' _end( |$)' "$OUT/obj/ee_core/ee_core.map" # the 64 KB region ends at 0x94000
# not the packed neutrino.elf: the launcher looks for the fork's options in the file (launcher.c)
build ee/loader "$OUT/neutrino_unpacked.elf"
mkdir -p "$REPO/dist/neutrino/modules"
cp "$OUT/neutrino_unpacked.elf" "$REPO/dist/neutrino/neutrino.elf"
cp "$OUT/irx/smap.irx" "$OUT/ee_core.elf" "$OUT/irx/raagent.irx" "$OUT/irx/cdvdman_emu.irx" "$REPO/dist/neutrino/modules/"
ls -la "$REPO/dist/neutrino" "$REPO/dist/neutrino/modules"
echo "copy dist/neutrino/ over mass0:/neutrino/ (official $BASE release)"
