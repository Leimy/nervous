#!/bin/sh
# Compare two fresh actors on the same verified module, cold and then warm.
set -eu
stock=$1
jit=$2
d=${3:?supply CASES with the saved fixtures}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nv-jit.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
unset nervous_loopjit nervous_avljit nervous_direct nervous_nested nervous_pairs nervous_child
require() {
    grep -E "$1" "$tmp/jit.stats" >/dev/null || {
        echo "missing $1 for $image $entry" >&2
        cat "$tmp/jit.stats" >&2
        exit 1
    }
}
compare() {
    image=$1 entry=$2
    printf '%s\n%s\n' "$3" "$3" >"$tmp/want"
    shift 3
    set -- -n 2 -s "$@" -X "$d/$image.nvb" "$entry"
    "$stock" "$@" >"$tmp/out" 2>"$tmp/stock.stats"
    cmp "$tmp/want" "$tmp/out"
    "$jit" "$@" >"$tmp/out" 2>"$tmp/jit.stats"
    cmp "$tmp/want" "$tmp/out"
    for mode in stock jit; do
        # Early yields and allocation patterns can change dispatch/GC counts.
        awk '/^trial / {print $2, $6, $10; n++} END {exit n != 2}' \
            "$tmp/$mode.stats" >"$tmp/$mode.cost"
    done
    cmp "$tmp/stock.cost" "$tmp/jit.cost"
}
inactive() {
    require '^stats: loop JIT 0 sites, 0 batches, 0 reductions$'
    require '^stats: AVL JIT 0 sites, 0 descents$'
}
compare lookup deep "\${'ok, 3999}"
inactive
export nervous_loopjit=1 nervous_avljit=1
compare lookup deep "\${'ok, 3999}"
require '^stats: AVL JIT [1-9][0-9]* sites, [1-9]'
require '^stats: loop JIT [1-9][0-9]* sites, [1-9]'
compare pressure pressure '${3072, 36864, ${260610, 1042440}}'
awk '/^stats: loop JIT / && $4>16 {sites=1}
     /^stats: JIT admission / && $4==512 && $6>0 && $8>0 {bounded=1}
     END {exit !(sites && bounded)}' "$tmp/jit.stats"
require '^stats: AVL JIT [1-9][0-9]* sites, [1-9]'
compare lookup main '${260610, 1042440}'
require '^stats: AVL JIT [1-9][0-9]* sites, [1-9]'
compare boxed main 1920
require '^stats: AVL JIT [1-9][0-9]* sites, [1-9]'
compare loops checksum_fair 93
inactive
compare loops checksum_fair 93 -G
inactive
compare loops through_fair 64
require '^stats: JIT direct [1-9]'
awk '/^stats: JIT slices / && $4>0 && $4==$6 {ok=1} END {exit !ok}' "$tmp/jit.stats"
compare loops heap_fair 5000
require '^stats: JIT heap [1-9]'
awk '/^trial / && $12>0 {n++} END {exit n!=2}' "$tmp/jit.stats"
compare loops arm_fair 256
require '^stats: JIT matches [1-9][0-9]* call exits, [1-9]'
compare loops widen 2305843009213694051
compare selector pair_fair 35840
require '^stats: JIT pairs [1-9]'
nervous_child=1 compare child child_fair 2885505024
require '^stats: JIT child [1-9]'
for bin in "$stock" "$jit"; do
    if "$bin" -X "$d/loops.nvb" bad_index >"$tmp/out" 2>"$tmp/err"; then
        echo 'out-of-bounds binary read succeeded' >&2
        exit 1
    fi
    grep -F 'fault match_fail' "$tmp/err" >/dev/null
done
compare loops arm_fair 256 -G
inactive
compare boxed main 1920 -G
inactive
echo 'ok - native ARM64 loops, AVL, calls, GC, reductions, fairness and fallback'
