# Inputs: old exec.c followed by new exec.c. Keep or restore the two legacy
# binbinget cases independently of whether the new binskip case is present.
FNR==1 {file++}
/^[ \t]*case Obinbinget:$/ {legacy++; inlegacy=1}
file==1 && inlegacy {old[legacy]=old[legacy] $0 "\n"}
file==1 && inlegacy && /^[ \t]*case Obinremget:$/ {
    sub(/[^\n]+\n$/, "", old[legacy]); inlegacy=0
}
file==1 {next}
file==2 && FNR==1 {legacy=0}
file==2 && /^[ \t]*case Obinskip:$/ {skip=1; skips++}
file==2 && skip && /^[ \t]*case Obinbinget:$/ {skip=0}
file==2 && skip && variant=="helper" {next}
file==2 && inlegacy && /^[ \t]*case Obinremget:$/ {inlegacy=0}
file==2 && inlegacy && variant=="skip" {
    if($0 ~ /^[ \t]*case Obinbinget:$/) printf "%s", old[legacy]
    next
}
{print}
END{if(legacy!=2 || skips!=1 || !old[1] || !old[2])exit 1}
