#!/bin/sh
# Builds and runs the host tests: build.sh <folder for the results>. Needs only a C++ compiler. About 20 s.
set -e
cd "$(dirname "$0")"
OUT="${1:-/tmp/rateofclimb-tests}"; mkdir -p "$OUT/screens"
SDK="$(cd ../../../.. && pwd)"
L=../Software/Libs; G=../Software/Apps/LVGL-GUI
F="-std=c++17 -Wall -Wextra -I $L/Header -I $G/gui/include"
S="$F -O1 -DROC_SIM -Wno-unused-parameter -isystem $SDK/Libs/Header -isystem $SDK/Tests/Host/support"
P=
c++ $F -O2 climb_test.cpp $L/Sources/Climb.cpp -o "$OUT/climb_test" & P="$P $!"
if [ -f $G/gui/src/Screens.cpp ]; then
    c++ $F -O2 screens_test.cpp $L/Sources/Log.cpp $G/gui/src/Canvas.cpp $G/gui/src/Screens.cpp $G/assets/images/*.cpp -o "$OUT/screens_test" & P="$P $!"
fi
c++ $S -c service_test.cpp -o "$OUT/service_test.o" & P="$P $!"
for s in Service Climb Log Store; do c++ $S -c $L/Sources/$s.cpp -o "$OUT/s_$s.o" & P="$P $!"; done
for s in Libs/Source/SensorLayer/SensorConnection Libs/Source/UnaLogger/Logger Tests/Host/support/KernelTestDoubles; do c++ $S -w -c "$SDK/$s.cpp" -o "$OUT/s_$(basename $s).o" & P="$P $!"; done
for p in $P; do wait $p; done
c++ "$OUT/service_test.o" "$OUT"/s_*.o -o "$OUT/service_test"
"$OUT/climb_test" > "$OUT/climb.txt" 2>&1 & A=$!
TZ=UTC "$OUT/service_test" > "$OUT/service.txt" 2>&1 & B=$!
if [ -x "$OUT/screens_test" ]; then "$OUT/screens_test" "$OUT/screens" || R=1; fi
wait $A || R=1
wait $B || R=1
cat "$OUT/climb.txt"; grep -v INFO "$OUT/service.txt"
exit ${R:-0}
