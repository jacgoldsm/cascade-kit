#!/bin/sh
if grep -qw avx2 /proc/cpuinfo && grep -qw bmi2 /proc/cpuinfo; then exec ./engine-avx2; fi
exec ./engine-generic
