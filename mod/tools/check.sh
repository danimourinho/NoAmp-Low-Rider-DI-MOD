#!/usr/bin/env bash
# The gate every MOD change passes before it goes to the builder (adapted from the MOD plugin
# playbook's tools/check.sh, github.com/Kiwooky/MOD-plugin-playbook, MIT).
#
#   mod/tools/check.sh [--no-qemu] [--ref <path to the desktop OfflineRender>]
#
# 1. builds the package .mk the way builder.mod.audio does: native, MOD Duo (arm32) and
#    Duo X / Dwarf (arm64); compiler warnings fail the gate
# 2. compares the hand-written TTL with DPF's generator, and load-checks the bundle (lv2info)
# 3. runs the desktop project's circuit tests (tests/*.cpp that need no JUCE) against the MOD build
#    of the circuit, natively and as Duo binaries under qemu
# 4. runs mod/tests/test_noamp.py on the plugin, natively and on the Duo build under qemu
#    (with --ref, also nulls the plugin against the desktop OfflineRender)
#
# Needs: g++ g++-arm-linux-gnueabihf g++-aarch64-linux-gnu qemu-user lilv-utils git make
#        python3 with numpy scipy.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
DPF_SHA=61d38eb638449647fb8395a35c5b8dab7e981ba7   # the DPF vendored in mod/dpf
CACHE="${PB_CACHE:-$HOME/.cache/mod-playbook}"
SKIP_QEMU=0 REF=""
while [ $# -gt 0 ]; do
  case "$1" in
    --no-qemu) SKIP_QEMU=1; shift;;
    --ref) REF="$2"; shift 2;;
    *) echo "unknown argument $1"; exit 2;;
  esac
done
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
step() { printf '\n== %s\n' "$*"; }
B=noamp-lrdi
PKG="$ROOT/mod/mod-plugin-builder/$B/$B.mk"

step "DPF TTL generator (DPF $DPF_SHA)"
if [ ! -x "$CACHE/dpf/utils/lv2_ttl_generator" ]; then
  mkdir -p "$CACHE"
  [ -d "$CACHE/dpf" ] || git clone -q https://github.com/DISTRHO/DPF.git "$CACHE/dpf"
  (cd "$CACHE/dpf" && git checkout -q "$DPF_SHA")
  make -s -C "$CACHE/dpf/utils/lv2-ttl-generator" >/dev/null
fi
echo ok

for T in native arm32 arm64; do
  step "build $T (package .mk)"
  SRC="$WORK/src-$T"; mkdir -p "$SRC"
  (cd "$ROOT" && git ls-files -z --cached --others --exclude-standard mod src | xargs -0 -I{} cp --parents {} "$SRC/")
  C=""; [ "$T" != native ] && C="CROSS=$T"
  LOG="$WORK/build-$T.log"
  if ! make -s -f "$HERE/package_harness.mk" PACKAGE="$PKG" SRC="$SRC" TGT="$WORK/tgt-$T" $C >"$LOG" 2>&1; then
    cat "$LOG"; echo "FAIL build $T"; exit 1
  fi
  if grep -qi "warning" "$LOG"; then grep -i -A3 "warning" "$LOG"; echo "FAIL: compiler warnings ($T)"; exit 1; fi
  file "$WORK/tgt-$T/usr/lib/lv2/$B.lv2/${B}_dsp.so" | cut -d, -f1-2
done
OUT="$WORK/tgt-native/usr/lib/lv2"

step "TTL vs DPF generator"
mkdir -p "$WORK/gen" && cp "$OUT/$B.lv2/${B}_dsp.so" "$WORK/gen/"
(cd "$WORK/gen" && "$CACHE/dpf/utils/lv2_ttl_generator" "./${B}_dsp.so" >/dev/null)
python3 "$HERE/ttlcmp.py" "$WORK/gen/${B}_dsp.ttl" "$OUT/$B.lv2/$B.ttl"

step "load check (lv2info)"
URI="$(grep -o '<[^>]*>' "$OUT/$B.lv2/manifest.ttl" | grep -v 'lv2plug\|w3.org\|\.so>\|\.ttl>\|#preset' | head -1 | tr -d '<>')"
LV2_PATH="$OUT" lv2info "$URI" | grep -E "^\s*Name:" | head -1
NP="$(LV2_PATH="$OUT" lv2info "$URI" | sed -n '/Presets:/,/^\s*$/p' | grep -c ' - ' || true)"
echo "factory presets: $NP"; [ "$NP" = 36 ] || { echo "FAIL: expected 36 presets"; exit 1; }

step "desktop circuit tests on the MOD build of the circuit"
TESTS="RCLowpassSmokeTest V1EarlyPresenceTest V1EarlyDriveTest V1EarlyRecoveryTest V1EarlyBlendLevelTest
V1EarlyToneStackTest V1EarlyOutputTest ZenerClipTest ClipDriveNormaliserTest ZenerCouplingCapTest
DryTapAlignmentTest TwinTPhaseProbe V1LateWetPolarityProbe ToneWarpShelfTest V1LateStagesTest
V1LateDriveTest V1LateGapDTest V2ClipHarmonicReducerTest V2RecoveryTest V2MidToneTest"
INC="-I$ROOT/src -I$ROOT/mod/shim -isystem $ROOT/mod/vendor/chowdsp_wdf/include"
g++ -std=c++17 -O2 -Wall -Wextra $INC "$ROOT/mod/tests/os_shim_test.cpp" -o "$WORK/os_shim_test"
"$WORK/os_shim_test" "$ROOT/mod/tests/os_ref.bin" | tail -1
for t in $TESTS; do
  g++ -std=c++17 -O2 -w $INC "$ROOT/tests/$t.cpp" -o "$WORK/$t"
  "$WORK/$t" >"$WORK/$t.log" 2>&1 || { cat "$WORK/$t.log"; echo "FAIL $t (native)"; exit 1; }
  if [ "$SKIP_QEMU" = 0 ]; then
    arm-linux-gnueabihf-g++ -std=c++17 -O2 -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -w $INC "$ROOT/tests/$t.cpp" -o "$WORK/$t.arm"
    qemu-arm -L /usr/arm-linux-gnueabihf "$WORK/$t.arm" >"$WORK/$t.arm.log" 2>&1 || { cat "$WORK/$t.arm.log"; echo "FAIL $t (Duo, qemu)"; exit 1; }
    echo "pass  $t  (native + Duo)"
  else
    echo "pass  $t  (native)"
  fi
done

step "plugin tests (native)"
DSRC="$CACHE/dpf/distrho/src"
gcc -O2 -I"$DSRC" -I"$DSRC/lv2" "$HERE/lv2host.c" -o "$WORK/lv2host" -ldl
PB_TOOLS="$HERE" PB_SO="$OUT/$B.lv2/${B}_dsp.so" PB_HOST="$WORK/lv2host" NOAMP_REF="$REF" python3 "$ROOT/mod/tests/test_noamp.py"
if [ "$SKIP_QEMU" = 0 ]; then
  step "plugin tests (Duo build under qemu)"
  arm-linux-gnueabihf-gcc -O2 -I"$DSRC" -I"$DSRC/lv2" "$HERE/lv2host.c" -o "$WORK/lv2host-arm" -ldl
  PB_TOOLS="$HERE" PB_SO="$WORK/tgt-arm32/usr/lib/lv2/$B.lv2/${B}_dsp.so" PB_HOST="qemu-arm -L /usr/arm-linux-gnueabihf $WORK/lv2host-arm" python3 "$ROOT/mod/tests/test_noamp.py"
fi
step "ALL CHECKS PASSED"
