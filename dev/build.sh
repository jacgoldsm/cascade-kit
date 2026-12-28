#!/bin/sh
# build.sh [HID] [OUTDIR]: builds the engine and dev tools (in parallel) into OUTDIR (default /tmp)
cd "$(dirname "$0")/.."; H=${1:-256}; O=${2:-/tmp}; mkdir -p $O; F="-O3 -std=c++17 -mavx2 -mbmi2 -mpopcnt -mfma -DHID=$H"; C=submission/cascade.cpp
g++ $F -o $O/eng$H submission/main.cpp $C & a=$!
g++ $F -o $O/cascade-ref dev/ref.cpp $C & b=$!
g++ $F -march=native -pthread -o $O/datagen$H dev/datagen.cpp $C & c=$!
g++ $F -march=native -pthread -o $O/spsa$H dev/spsa.cpp $C & d=$!
g++ $F -march=native -mprefer-vector-width=512 -ffast-math -pthread -o $O/train$H dev/train.cpp $C & e=$!
r=0; for p in $a $b $c $d $e; do wait $p || r=1; done; exit $r
