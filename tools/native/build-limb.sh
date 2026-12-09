#!/bin/sh
# Build a native executor in a 9front checkout using the host's Python 3.
set -eu
target=native
if [ "${1-}" = "--check" ]; then target=native-check; shift; fi
if [ "$#" -lt 2 ]; then
    echo "usage: $0 [--check] GUEST-CHECKOUT MODULE.nv[b] ..." >&2
    exit 2
fi
root=$1
shift
case "$root" in /*) ;; *) echo "expected an absolute guest checkout path" >&2; exit 2;; esac
export VZRUN=${VZRUN:-vzrun}
put=${VZPUT:-vzput.sh}
quote_rc() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/''/g")"; }
repo=$(quote_rc "$root")
run() { "$VZRUN" -t 300 "rfork e; cd $repo || exit checkout
$1"; }

umask 077
work=$(mktemp -d /tmp/nervous-native-build.XXXXXXXX)
scratch=/tmp/${work##*/}
trap 'rm -rf "$work"' EXIT
run 'mk nervous' >&2
for tool in generate derive; do
    run "cat tools/native/$tool.py" >"$work/$tool.py"
done
i=0
for source do
    file=$(quote_rc "$source")
    run "rc tools/native/bytecode.rc $file" >"$work/$i.nvb"
    i=$((i+1))
done
# Preserve module order even for ten or more selections.
set --
j=0
while [ "$j" -lt "$i" ]; do
    set -- "$@" "$work/$j.nvb"
    j=$((j+1))
done
python3 "$work/generate.py" -o "$work/loops.c" "$@"

run "mkdir $scratch && echo native >$scratch/.owned"
if ! "$put" "$work/loops.c" "$scratch/loops.c"; then
    echo "Transfer failed. Guest scratch: $scratch" >&2
    exit 1
fi
if ! run "mk $target 'NATIVEPACK=$scratch/loops.c' >$scratch/build.log >[2=1] || {cat $scratch/build.log >[1=2]; exit build}
cat $scratch/build.log"; then
    echo "Native build failed. Generated C and build log: $scratch" >&2
    exit 1
fi
run "test -f $scratch/.owned && cd /tmp && rm -r $scratch"
echo "Built $root/nervous-native"
