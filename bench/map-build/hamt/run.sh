#!/bin/sh
# Run with sh from a Mac copy of this experiment. Keep the same copy on limb.
set -eu
umask 077
here=$(CDPATH= cd "$(dirname "$0")" && pwd)
test "$#" = 1 || { echo 'usage: sh run.sh new-result-directory' >&2; exit 2; }
export VZRUN=${VZRUN:-$HOME/srcs/9vz/vzrun/vzrun}
get=${VZGET:-$HOME/srcs/gcc-9front/scripts/vzget-tree.sh}
host=${NV_HOST:-$HOME/srcs/nervous-linux}
mkdir "$1"
cd "$1"
mkdir logs
w=/tmp/nervous/hamt-mac-$$
root=/usr/dave/work/nervous
exp=bench/map-build/hamt
"$VZRUN" -t 180 "rfork en; cd $root || exit dir; rc $exp/setup.rc $w $exp" >logs/limb-check.log || {
    echo "Check logs/limb-check.log and $w on limb" >&2
    exit 1
}
cleanup() {
    "$VZRUN" -t 40 "cd $root && test -f $w/tree/runner && rm -r $w" || echo "Check $w on limb" >&2
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
"$VZRUN" "cd $w/tree || exit dir; mkdir ../host || exit mkdir; tar c include/*.h lib/*.c lib/*.h platform/darwin tests/darwin | @{cd ../host && tar x}"
"$get" "$w/host" "$PWD/dev"
"$get" "$w/images" "$PWD/images"
(
    cd dev
    for p in "$host"/patches/0[123]-*.patch; do
        git apply "$p"
    done
    make -f platform/darwin/Makefile PLAN9="$HOME/srcs/plan9port" CASES="$host/cases" jit-check
) >logs/mac-jit.log 2>&1 || { tail -15 logs/mac-jit.log; exit 1; }
python3 "$here/mac-check.py" >logs/mac-check.log
python3 "$here/measure.py" "$w" raw 18
