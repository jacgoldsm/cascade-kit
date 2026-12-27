#!/bin/bash
# loop.sh FIRST LAST SECS NODES THREADS : alternate self-play and training; keeps the last generations' data
D=/tmp/d; mkdir -p $D
for g in $(seq $1 $2); do
  p=$((g-1)); /tmp/gen2/datagen128 net=$D/n$p.bin out=$D/g$g.bin nodes=$4 secs=$3 threads=$5 seed=$((g*100)) >> $D/loop.log
  f=""; for k in $(seq $((g>4?g-4:(g>1?1:0))) $g); do f="$f $D/g$k.bin"; done
  /tmp/gen2/train128 out=$D/n$g.bin threads=$5 epochs=${6:-7} lambda=0.65 lr=1.5e-3 $f | tail -1 >> $D/loop.log
done
echo done >> $D/loop.log
