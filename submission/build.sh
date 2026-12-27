#!/bin/sh
# Builds an AVX2 engine and a portable fallback; run.sh picks one at start-up.
set -e
S="main.cpp cascade.cpp"; F="-O3 -std=c++17 -DEMBED_NET -static-libstdc++ -static-libgcc"
g++ $F -mavx2 -mbmi -mbmi2 -mpopcnt -mfma -o engine-avx2 $S
g++ $F -o engine-generic $S
