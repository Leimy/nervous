#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=${1:?supply a fresh output directory name}
mkdir "$out"
sw_vers > "$out/platform"
sysctl hw.ncpu hw.memsize >> "$out/platform"
erl +S 1:1 -noshell -eval 'io:format("~s~p ~p~n",[erlang:system_info(system_version),erlang:system_info(emu_flavor),erlang:system_info(system_architecture)]),halt().' >> "$out/platform"
erts=$(erl +S 1:1 -noshell -eval 'io:format("~s/erts-~s/bin/beam.smp",[code:root_dir(),erlang:system_info(version)]),halt().')
shasum -a 256 "$erts" *.beam forest.bin > "$out/build.sha256"
erl +S 1:1 -noshell -eval 'native_runner:verify(),ok=frame_bench:run(),halt().' > "$out/parity"
for i in $(seq 1 16); do
  erl +S 1:1 -noshell -eval "ok=native_runner:block($i),halt()."
done > "$out/forest"
(cd "$out" && ERL_AFLAGS="-pa \"$(cd .. && pwd)\"" python3 ../run.py && python3 ../summary.py > burst-summary)
