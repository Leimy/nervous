#!/bin/sh
# Rebuild the integrated native loops and compare both executors on zombie.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: $0 NEW-RESULTS-DIR [ZOMBIE-HOST]" >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export VZRUN=${VZRUN:-vzrun}
put=${VZPUT:-vzput.sh}
get=${VZGET:-vzget-tree.sh}
host=${2:-${ZOMBIE_HOST:-radio.leimy.omg.lol}}
case "$host" in ''|-*|*[!A-Za-z0-9.-]*) echo 'Expected a hostname or IPv4 address' >&2; exit 2;; esac
"$VZRUN" -t 15 'cd / && ~ $sysname limb && ~ $objtype arm64 && echo ready $sysname $objtype'
umask 077
mkdir "$1"
out=$(CDPATH= cd -- "$1" && pwd)
work=$(mktemp -d /tmp/nervous-integrated-amd64.XXXXXXXX)
scratch=/tmp/${work##*/}
trap 'rm -rf "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
run() {
    "$VZRUN" -t "$1" "rfork e; cd $scratch && test -f .owner || exit scratch
$2"
}
echo "Limb staging directory: $scratch"
"$VZRUN" -t 30 "cd /tmp && mkdir $scratch && cd $scratch && echo integrated >.owner"
"$put" "$here/stage.rc" "$scratch/stage.rc"
run 600 'rc stage.rc' >"$out/staging.log"
"$get" "$scratch/modules" "$work/modules"
"$get" "$scratch/generator" "$work/generator"
gen=$work/generator/generate.py
mods=$work/modules
python3 "$gen" -o "$work/checks.c" "$mods/forest.nvb" "$mods/sonar.nvb" "$mods/fair.nvb"
python3 "$gen" -o "$work/loops.c" "$mods/forest.nvb" "$mods/sonar.nvb"
cp "$here/bench-native.rc" "$work/"
COPYFILE_DISABLE=1 tar --format=ustar -czf "$work/code.tgz" -C "$work" checks.c loops.c bench-native.rc
"$put" "$work/code.tgz" "$scratch/code.tgz"
"$put" "$here/zombie.rc" "$scratch/zombie.rc"

remote=0
origin=/mnt/term$scratch
run 3600 "cd /tmp && rcpu -h '$host' -c 'cd /tmp && rc $origin/zombie.rc $origin'" || remote=$?
if [ "$remote" -eq 2 ]; then
    echo "Check $scratch/phase and $scratch/zombie-path on limb after the bridge recovers." >&2
    exit "$remote"
fi
if run 30 'test -d results'; then "$get" "$scratch/results" "$out"; fi
if [ "$remote" -ne 0 ]; then
    run 30 'for(f in phase zombie-path) if(test -f $f) cat $f' >&2 || :
    echo "Retained diagnostics under $scratch/results on limb." >&2
    exit "$remote"
fi
grep -Fqx passed "$out/completion"
grep -Fqx 'all nervous regression suites passed' "$out/suite.log"
python3 "$here/audit-native.py" "$out" >"$out/summary.txt"
run 120 "grep -s '^passed\$' results/completion && cd /tmp && rm -r $scratch"
cat "$out/summary.txt"
