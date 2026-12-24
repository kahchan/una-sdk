#!/bin/sh
# Builds and runs the host tests: build.sh <folder for the results>. Needs only a C++ compiler.
set -e
cd "$(dirname "$0")"
OUT="${1:-/tmp/saturdayfive-tests}"; mkdir -p "$OUT/screens"
SDK="$(cd ../../../.. && pwd)"
GPX="${GPX:-$SDK/../design/gpx}"
L=../Software/Libs; G=../Software/Apps/LVGL-GUI
F="-std=c++17 -Wall -Wextra -I $L/Header -I $G/gui/include"
c++ $F -O1 run_test.cpp $L/Sources/Run.cpp $L/Sources/Route.cpp -o "$OUT/run_test" & A=$!
c++ $F -O2 -fno-vectorize -fno-slp-vectorize screens_test.cpp $L/Sources/Run.cpp $L/Sources/Route.cpp $L/Sources/Qr.cpp $G/gui/src/Canvas.cpp $G/gui/src/Rosette.cpp $G/gui/src/Screens.cpp $G/assets/images/glyphs.cpp -o "$OUT/screens_test" & B=$!
cc -O1 -c -I "$SDK/ThirdParty/coreJSON/source/include" "$SDK/ThirdParty/coreJSON/source/core_json.c" -o "$OUT/core_json.o" & D=$!
c++ $F -O1 -DFIVE_SIM -Wno-unused-parameter -isystem "$SDK/Libs/Header" -isystem "$SDK/Tests/Host/support" -isystem "$SDK/ThirdParty/coreJSON/source/include" -c service_test.cpp -o "$OUT/service_test.o" & C=$!
c++ $F -O1 -DFIVE_SIM -Wno-unused-parameter -isystem "$SDK/Libs/Header" -isystem "$SDK/Tests/Host/support" -c seed_year.cpp -o "$OUT/seed_year.o" & P="$P $!"
for s in Service Run Route Store; do c++ $F -O1 -DFIVE_SIM -Wno-unused-parameter -isystem "$SDK/Libs/Header" -c $L/Sources/$s.cpp -o "$OUT/s_$s.o" & P="$P $!"; done
for s in SensorLayer/SensorConnection UnaLogger/Logger AppConfig/AppConfig JSON/JsonStreamReader JSON/JsonStreamWriter; do c++ -std=c++17 -w -I "$SDK/Libs/Header" -I "$SDK/ThirdParty/coreJSON/source/include" -c "$SDK/Libs/Source/$s.cpp" -o "$OUT/s_$(basename $s).o" & P="$P $!"; done
c++ -std=c++17 -w -I "$SDK/Libs/Header" -c "$SDK/Tests/Host/support/KernelTestDoubles.cpp" -o "$OUT/s_doubles.o" & P="$P $!"
for p in $A $B $C $D $P; do wait $p; done
c++ "$OUT"/service_test.o "$OUT"/s_*.o "$OUT/core_json.o" -o "$OUT/service_test"
c++ "$OUT"/seed_year.o "$OUT"/s_*.o "$OUT/core_json.o" -o "$OUT/seed_year"
"$OUT/run_test" "$GPX" > "$OUT/run.txt" 2>&1 & A=$!
"$OUT/service_test" "$GPX" > "$OUT/service.txt" 2>&1 & C=$!
"$OUT/screens_test" "$GPX" "$OUT/screens" || R=1
wait $A || R=1
wait $C || R=1
cat "$OUT/run.txt"; grep -v INFO "$OUT/service.txt"
exit ${R:-0}
