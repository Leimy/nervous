#!/bin/sh
# From a Mac copy of this lab. Install the same lab on limb.
set -eu
umask 077
here=$(CDPATH= cd "$(dirname "$0")" && pwd)
test "$#" = 1 || { echo 'usage: sh run.sh new-results-dir' >&2; exit 2; }
export VZRUN=${VZRUN:-$HOME/srcs/9vz/vzrun/vzrun}
get=${VZGET:-$HOME/srcs/gcc-9front/scripts/vzget-tree.sh}
host=${NV_HOST:-$HOME/srcs/nervous-linux}
mkdir "$1"
cd "$1"
mkdir logs
w=/tmp/nervous/retain-$$
root=/usr/dave/work/nervous
d=$root/bench/map-build/hamt-retention
"$VZRUN" -t 180 "rfork en; cd $root || exit dir; rc $d/build.rc $w $d" >logs/limb-build.log || {
    echo "See logs/limb-build.log and $w on limb" >&2
    exit 1
}
cleanup() {
    "$VZRUN" -t 40 "cd $root && test -f $w/tree/profiler && rm -r $w" || echo "Check $w on limb" >&2
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
"$VZRUN" "cd $w/tree || exit tree; mkdir ../host || exit mkdir; tar c include/*.h lib/*.c lib/*.h platform/darwin tests/darwin | @{cd ../host && tar x}"
"$get" "$w/host" "$PWD/dev"
"$get" "$w/images" "$PWD/images"
"$VZRUN" -t 60 "cd $w/tree && rc $d/equal.rc $d && rc $d/smoke.rc" >logs/limb-smoke.log
(
    cd dev
    for p in "$host"/patches/0[123]-*.patch; do git apply "$p"; done
    make -f platform/darwin/Makefile PLAN9="$HOME/srcs/plan9port" build/darwin/nv-darwin build/darwin/nv-darwin-jit
    git apply "$here/equal.diff"
    make -f platform/darwin/Makefile PLAN9="$HOME/srcs/plan9port" OUT=build/equal build/equal/nv-darwin-jit
) >logs/mac-build.log 2>&1 || { tail -12 logs/mac-build.log; exit 1; }
python3 "$here/sample.py" "$w" paired
python3 "$here/sample.py" "$w" control --equal
python3 "$here/interpreter.py" >logs/mac-interpreter.log
