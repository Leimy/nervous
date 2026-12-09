#!/bin/sh
# Usage: sh run-erlang.sh FOREST-INPUT NEW-RESULTS
set -eu
[ "$#" -eq 2 ] || { echo "usage: $0 FOREST-INPUT NEW-RESULTS" >&2; exit 2; }
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
input=$1
out=$2
mkdir "$out"
python3 - "$input" <<'PY'
import hashlib
from pathlib import Path
import sys
if hashlib.sha1(Path(sys.argv[1]).read_bytes()).hexdigest() != '175c67530eaec99dc01a07505d768d4e6a7bfb01':
    raise SystemExit('Forest input differs from the measured fixture')
PY
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
erlc -Werror -o "$work" "$here/full.erl" "$here/sonar_ref.erl" "$here/compare_ref.erl"
erl +S 1:1 -noshell -eval 'io:format("~s~p schedulers ~p online ~p flavor ~p~n", [erlang:system_info(system_version), erlang:system_info(system_architecture), erlang:system_info(schedulers), erlang:system_info(schedulers_online), erlang:system_info(emu_flavor)]), halt().' >"$out/erlang-machine.txt"
erl +S 1:1 -noshell -pa "$work" -eval '[P]=init:get_plain_arguments(),compare_ref:verify(P),halt().' -extra "$input" >"$out/erlang-verify.txt"
for series in 1 2; do
    case "$series" in 1) tag=first;; 2) tag=second;; esac
    erl +S 1:1 -noshell -pa "$work" -eval '[N,P]=init:get_plain_arguments(),compare_ref:series(list_to_integer(N),P),halt().' -extra "$series" "$input" >"$out/erlang-$tag.trials"
done
