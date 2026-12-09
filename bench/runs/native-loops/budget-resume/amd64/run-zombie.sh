#!/bin/sh
# Reproduce the two ABI-specific builds from limb's working Nervous tree.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: $0 NEW-HOST-RESULTS [ZOMBIE-HOST]" >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export VZRUN=${VZRUN:-vzrun}
put=${VZPUT:-vzput.sh}
get=${VZGET:-vzget-tree.sh}
host=${2:-${ZOMBIE_HOST:-radio.leimy.omg.lol}}
case "$host" in ''|-*|*[!A-Za-z0-9.-]*) echo 'Expected hostname or IPv4 address' >&2; exit 2;; esac
"$VZRUN" -t 15 'cd / && ~ $sysname limb && ~ $objtype arm64 && echo ready $sysname $objtype'
umask 077
mkdir "$1"
out=$(CDPATH= cd -- "$1" && pwd)
w=$(mktemp -d /tmp/nervous-amd64-resume.XXXXXXXX)
id=${w##*/}
trap 'rm -rf "$w"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
run() { "$VZRUN" -t "$1" "rfork e; cd '$w' && ~ \`{cat .owner} '$id' || exit scratch
$2"; }
echo "Limb stage: $w"
"$VZRUN" -t 15 "cd /tmp && mkdir '$w' && echo '$id' >'$w/.owner'"
"$put" "$here/../../amd64/stage.rc" "$w/stage.rc"
run 600 'rc stage.rc' >"$out/stage.log"
"$get" "$w/modules" "$w/modules"
files='lib/exec.c lib/native.c include/nvnative.h tools/native/derive.py'
run 60 "cd tree && tar c $files tools/native/generate.py" >"$w/after.tar"
mkdir "$w/overlay"
tar -xf "$w/after.tar" -C "$w/overlay"
cd "$w"
mods="$w/modules"
gen=overlay/tools/native/generate.py
python3 "$gen" -o new.c "$mods/forest.nvb" "$mods/sonar.nvb"
python3 "$gen" -o checks.c "$mods/forest.nvb" "$mods/sonar.nvb" "$mods/fair.nvb"
(cd overlay && patch -f -p1 <"$here/before.patch" &&
    shasum -a 1 -c <<'SUM'
e43d66e333d8af8da54ef2e0758ce66fade330f6  lib/exec.c
a7505ebc528bcee17d0bfbb399b21d026d387866  lib/native.c
63d93abbab59f206ae058b9bacb9d6dbd5e4f699  include/nvnative.h
15b20dd3c5e581b367f576a414a958fede806a5a  tools/native/derive.py
416dcbc31c91eb6605b9dfe0fc9ea079b4f13b19  tools/native/generate.py
SUM
)
python3 "$gen" -o old.c "$mods/forest.nvb" "$mods/sonar.nvb"
export COPYFILE_DISABLE=1
tar --format=ustar -czf before-overlay.tgz -C overlay $files
tar --format=ustar -czf code.tgz old.c new.c checks.c before-overlay.tgz
tar --format=ustar -czf upload.tgz code.tgz -C "$here" zombie.rc -C "$here/.." matched.rc
"$put" "$w/upload.tgz" "$w/upload.tgz"
run 60 'tar xzf upload.tgz'
remote=0
origin=/mnt/term$w
run 3600 "cd /tmp && rcpu -h '$host' -c 'cd /tmp && rc $origin/zombie.rc $origin'" || remote=$?
if [ "$remote" -eq 2 ]; then
    echo "Bridge failure. Check $w/phase and $w/zombie-path on limb before retrying." >&2
    exit 2
fi
if run 30 'test -d results'; then "$get" "$w/results" "$out"; fi
if [ "$remote" -ne 0 ]; then
    # A returned failure record means zombie finished copying its diagnostics.
    if [ -f "$out/failure" ]; then
        run 60 'for(f in *) if(! ~ $f .owner results phase zombie-path) rm -r $f || exit prune' || :
    fi
    run 30 'for(f in phase zombie-path) if(test -f $f) cat $f' >&2 || :
    echo "Guest diagnostics available through $w/results on limb." >&2
    exit "$remote"
fi
grep -Fqx passed "$out/completion"
for kind in stock native; do
    grep -Fqx 'all nervous regression suites passed' "$out/$kind-suite.log"
done
for s in first second; do
    python3 "$here/../summarize.py" "$out/$s-trials" >"$out/$s-summary.tmp"
    # The optional limb fallback estimate in this shared report is arm64-specific.
    sed '/^paired median saved: /s/ (.*$//' "$out/$s-summary.tmp" >"$out/$s-summary.txt"
    rm "$out/$s-summary.tmp"
    cat "$out/$s-summary.txt"
done
run 60 "grep -s '^passed\$' results/completion && cd /tmp && rm -r '$w'"
