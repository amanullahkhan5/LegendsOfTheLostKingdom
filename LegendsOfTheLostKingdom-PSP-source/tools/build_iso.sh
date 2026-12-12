#!/bin/sh
# Packages the compiled game into dist/:
#   dist/LegendsOfTheLostKingdom.iso       (UMD-style disc image for PPSSPP)
#   dist/PSP/GAME/LOTLK/EBOOT.PBP          (memory-stick homebrew format, also works in PPSSPP)
# Run after `make`.
set -e
cd "$(dirname "$0")/.."

TITLE="Legends of the Lost Kingdom"
DISC_ID="LOTK00001"
PRX="${1:-LOTLK.prx}"

[ -f "$PRX" ] || { echo "error: $PRX not found - run make first"; exit 1; }
[ -f EBOOT.PBP ] || { echo "error: EBOOT.PBP not found - run make first"; exit 1; }

rm -rf build_iso dist
mkdir -p build_iso/PSP_GAME/SYSDIR build_iso/PSP_GAME/USRDIR dist/PSP/GAME/LOTLK

cp "$PRX" build_iso/PSP_GAME/SYSDIR/EBOOT.BIN
cp "$PRX" build_iso/PSP_GAME/SYSDIR/BOOT.BIN
cp assets/ICON0.PNG build_iso/PSP_GAME/ICON0.PNG
cp assets/PIC1.PNG build_iso/PSP_GAME/PIC1.PNG
python3 tools/make_sfo.py build_iso/PSP_GAME/PARAM.SFO "$TITLE" "$DISC_ID"
printf '%s|0000000000000001|0001|G' "$(echo $DISC_ID | sed 's/^\(....\)/\1-/')" > build_iso/UMD_DATA.BIN

if command -v genisoimage >/dev/null 2>&1; then MKISO="genisoimage"
elif command -v mkisofs >/dev/null 2>&1; then MKISO="mkisofs"
elif command -v xorriso >/dev/null 2>&1; then MKISO="xorriso -as mkisofs"
else echo "error: need genisoimage, mkisofs or xorriso"; exit 1; fi

$MKISO -quiet -iso-level 4 -A "PSP GAME" -V "LOTLK" -sysid "PSP GAME" -volset "LOTLK" \
    -o dist/LegendsOfTheLostKingdom.iso build_iso

cp EBOOT.PBP dist/PSP/GAME/LOTLK/EBOOT.PBP
rm -rf build_iso
echo "Built:"; ls -la dist dist/PSP/GAME/LOTLK
