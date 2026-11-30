#!/bin/sh
# build.sh - microprogramas de GPUDEMO (gpu/*.asm -> pk_*.h) y de GPUDEMO2
# (gpu2/*.asm -> pk2_*.h, las escenas reescritas para los canales v2; las
# demas son las de GPUDEMO). Despues, con z88dk:
#   zcc +cpm -compiler=sdcc -SO3 gpudemo.c scenes.c hw.c -o GPUDEMO.COM -create-app
#   zcc +cpm -compiler=sdcc -SO3 -DGPUDEMO2 gpudemo.c scenes.c hw.c -o GPUDEMO2.COM -create-app
# Uso (desde aleste-xi-bios): sh dos/demo/build.sh [ensamblador de la GPU]
# Shaeon (Carlos Palmero).
set -e
cd "$(dirname "$0")"
ASM=${1:-../../deps/lx-gpu-rtl/build/asm}
for f in gpu/*.asm; do
    n=$(basename "$f" .asm)
    python3 mkpkth.py "$f" "pk_$n.h" "pk_$n" "$ASM"
done
for f in gpu2/*.asm; do
    n=$(basename "$f" .asm)
    python3 mkpkth.py "$f" "pk2_$n.h" "pk_$n" "$ASM"
done
