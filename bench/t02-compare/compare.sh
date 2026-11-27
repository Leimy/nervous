#!/bin/bash
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/nervous-t02.XXXXXX")
echo "Host results: $out"
runner=${VZRUN:-/Users/dave/srcs/9vz/vzrun/vzrun}
scripts=${CONDUIT_SCRIPTS:-/Users/dave/srcs/gcc-9front/scripts}
"$runner" -t 180 "$(cat "$here/build.rc")" || { echo 'Inspect /tmp/nervous and its results/*.build on guest' >&2; exit 1; }
"$scripts/vzput.sh" "$here/run.rc" /tmp/nervous/results/run.rc
"$runner" -t 360 'cd /tmp/nervous && rc results/run.rc'
"$scripts/vzget-tree.sh" /tmp/nervous/results "$out"
cp "$here/analyze.py" "$out/"
python3 "$out/analyze.py"
"$runner" 'cd /tmp && rm -r /tmp/nervous'
