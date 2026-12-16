#!/bin/bash
set -eo pipefail
cd /slot/ram
mkdir tmp
export TMPDIR=$PWD/tmp TEMP=$PWD/tmp TMP=$PWD/tmp
tar xf /slot/source.tar
if [ "$1" = prepare ]; then
    make -o generated/.prepared -j4 -f fixed.mk fixed > /slot/fixed.log 2>&1
    exit 0
fi
tar xf /slot/fixed.tar
mkdir tmp/inc
make -j3 -f session.mk warm > /slot/warm.log 2>&1
if [ "$INCREMENTAL" = 1 ]; then
    cp generated/Harness{SceneComponent,State}.{cpp,hpp} game/
    make -f session.mk edit >> /slot/warm.log 2>&1
fi
if [ "$COMPACT" = 1 ]; then
    gcc -std=c11 -O2 -Wall -Werror blocks.c -o blocks
    cp build/helengine_ps2.elf /slot/previous.elf
    mv build/helengine_ps2.elf previous.elf
    make -n -f session.mk edit > edit.sh
fi
echo ready
while read -r index; do
    [[ "$index" =~ ^[0-9]+$ ]] || exit 2
    cp /slot/edit/*.hpp /slot/edit/*.cpp game/
    if [ "$COMPACT" = 1 ]; then
        bash -ex edit.sh > log 2>&1 || { cp log /slot/; exit 1; }
    else
        make -f session.mk edit > log 2>&1 || { cp log /slot/; exit 1; }
    fi
    grep -q '^! /slot/ram/prefix.hpp.gch' log || { cp log /slot/; exit 2; }
    files=(build/helengine_ps2.elf)
    if [ "$FULL" = 1 ]; then
        files+=(build/helengine_ps2.map)
    fi
    sha256sum "${files[@]}" game/Harness{SceneComponent,State}.{cpp,hpp} > hashes &
    checksum=$!
    if [ "$COMPACT" = 1 ]; then
        ./blocks
        if [ ! -s /slot/blocks ]; then
            cp build/helengine_ps2.elf /slot/
        fi
        cp log phases /slot/
        wait "$checksum"
        mv build/helengine_ps2.elf previous.elf
    else
        cp "${files[@]}" log phases /slot/
        wait "$checksum"
    fi
    cp hashes /slot/
    echo "$index"
done
