#!/bin/sh
set -eu
erlc -Werror ref40.erl
for r in $(seq 1 12)
do
    erl +S 1:1 -noshell -eval "ok=ref40:run($r),halt()."
done
