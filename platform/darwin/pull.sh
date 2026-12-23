#!/bin/sh
# Copy a self-contained build subset and fresh bytecode from a running 9front.
# Use a new host directory, optionally supplying a private Forest input on limb.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: sh pull.sh new-host-directory [absolute-guest-grid]" >&2
    exit 1
fi
root=${NVROOT:-/usr/dave/work/nervous}
vz=${VZRUN:-$HOME/srcs/9vz/vzrun/vzrun}
get=${VZGET:-$HOME/srcs/gcc-9front/scripts/vzget-tree.sh}
export VZRUN="$vz"
out=$1
copy=
for path in "$root" "${2:-/}"; do
    case "$path" in
        *[!A-Za-z0-9./_+-]*) echo "simple absolute guest paths required" >&2; exit 1;;
        /*) ;;
        *) echo "absolute guest paths required" >&2; exit 1;;
    esac
done
umask 077
mkdir "$out"
tmp=/tmp/nervous/m42-pull-$$
if [ "$#" = 2 ]; then copy="cp $2 $tmp/cases/forest.txt || exit grid"; fi
"$vz" "cd $root && mkdir -p /tmp/nervous && mkdir $tmp || exit scratch"
trap '"$vz" "cd $root && rm -r $tmp"' EXIT
"$vz" -t 120 "cd $root && mk nervous || exit build
rc tests/darwin/save.rc $tmp/cases || exit save
$copy
tar cf $tmp/src.tar include/*.h lib/*.c lib/*.h platform/darwin tests/darwin bench/m42 || exit pack
cd $tmp && tar xf src.tar && rm src.tar || exit unpack"
"$get" "$tmp" "$out"
cd "$out"
make -f platform/darwin/Makefile CASES=cases check
