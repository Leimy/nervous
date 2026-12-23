#!/bin/sh
set -eu
bin=$1
d=${2:?supply CASES with the saved fixtures}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nv-check.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
ok() {
    want=$1
    shift
    got=$("$bin" "$@")
    if [ "$got" != "$want" ]; then
        echo "$* returned $got, expected $want" >&2
        exit 1
    fi
}
reject() {
    want=$1
    shift
    if "$bin" "$@" >"$tmp/out" 2>"$tmp/err"; then
        echo "unexpected success for $*" >&2
        exit 1
    fi
    grep -F "$want" "$tmp/err" >/dev/null || { cat "$tmp/err" >&2; exit 1; }
}
smoke=$d/smoke.nvb
ok "'ok" -X "$d/collections.nvb" main
ok "'ok" -X "$d/collections.nvb" churn
ok "'ok" -G -X "$d/collections.nvb" mailbox
ok "'ok" -X "$d/functions.nvb" main
ok "'ok" -G -X "$d/functions.nvb" main
ok "'ok" -G -X "$d/functions.nvb" send
ok "'ok" -X "$d/functions.nvb" fair
ok 20000 -X "$d/functions.nvb" tail
ok 8390656 -X "$d/functions.nvb" growth
reject bad_function -X "$d/functions.nvb" invalid
reject function_clause -X "$d/functions.nvb" wrong
ok 42 -p 1 -X "$smoke" watch
ok 42 -X "$smoke" timer
ok 3.75 -X "$smoke" float_sum
ok 9223372036854775807 -X "$smoke" plus 9223372036854775806 1
reject overflow -X "$smoke" plus 9223372036854775807 1
reject intentional -X "$smoke" crash
reject deadlock -X "$smoke" wait
reject usage -p 2 -X "$smoke" watch
reject 'regular file' -I -X "$smoke" watch </dev/null
sed '1s/module/broken/' "$smoke" >"$tmp/bad"
reject 'expected module' -X "$tmp/bad" watch
sed '1,/^0: /s/^0: .*/0: jump 9999999/' "$smoke" >"$tmp/bad"
reject 'target' -X "$tmp/bad" watch
ok 1400000 -X "$d/arithmetic.nvb" main 1 700000
ok 22044 -X "$d/prime.nvb" count 2 250000 0
ok 200 -G -X "$d/ring.nvb" main 10 20
ok 400000 -X "$d/rings.nvb" run
printf '#.#\n...\n#.#\n' >"$tmp/grid"
ok '1
1' -n 2 -I -X "$d/forest.nvb" main <"$tmp/grid"
ok 1 -I -X "$d/forest.nvb" part2 <"$tmp/grid"
echo 'ok - saved bytecode, verifier, arithmetic, actors, GC, deadlines and file input'
