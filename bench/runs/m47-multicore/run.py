"""Matched warm timings. From a fresh host output directory, run
python3 /path/to/run.py /tmp/nervous/.../measure
after building the guest driver and saved image with build.rc."""
import itertools
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys

HERE = Path(__file__).resolve().parent
VZ = os.getenv("VZRUN", str(Path.home() / "srcs/9vz/vzrun/vzrun"))
WAVES, SKIP = 10, 3
JOBS = {"folds": 6444023808, "builds": 65536, "services": 202113024}
ALIAS = {"fold": "folds", "maps": "builds", "service": "services"}
WORK = {}
ROWS = []
REPLAY = "--summarize" in sys.argv


def read_block(lines, r, p, mode, name):
    times = []
    extra = ["-"] * 9
    for line in lines:
        fields = line.split()
        if len(fields) == 5 and fields[0] == str(p) and ALIAS.get(fields[1], fields[1]) == name:
            assert int(fields[2]) == len(times) and int(fields[4]) == JOBS[name], line
            times.append(int(fields[3]))
    assert len(times) == WAVES and min(times) > 0, (p, mode, name, times)
    if mode != "otp":
        totals, = [s.split()[1:] for s in lines if s.startswith("totals ")]
        raw, gc, dispatch, sent, steals, waits = map(int, totals)
        assert sent == WAVES * (4112 if name == "services" else 16)
        work = raw - 3 * waits
        assert WORK.setdefault(name, work) == work, (name, work, WORK)
        jit, = [int(s.split()[7]) for s in lines if s.startswith("stats: loop JIT ")]
        assert (jit > 0) == (mode == "on")
        workers = [s.split() for s in lines if s.startswith("stats: JIT worker ")]
        if p > 1 and mode == "on":
            assert len(workers) == p and sum(int(s[6]) for s in workers) == jit
        active = sum(int(s[4]) > 0 for s in workers) if p > 1 else int(jit > 0)
        resumes = sum(int(s[10]) for s in workers)
        busiest = max((int(s[6]) for s in workers), default=jit)
        extra = [raw, waits, gc, dispatch, steals, jit, active, resumes, busiest]
    med = statistics.median(times[SKIP:])
    ROWS.append([r, p, mode, name, med] + extra)


def block(tag, cmd):
    path = Path(tag + ".log")
    if not REPLAY:
        if path.exists():
            sys.exit("use a fresh output directory or --summarize for existing logs")
        got = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             timeout=120, text=True)
        if got.returncode:
            sys.exit(got.stdout[-2000:])
        path.write_text(got.stdout)
    return path.read_text().splitlines()


def guest_block(r, p, guest):
    modes = (0, 1) if (r + (p == 2)) % 2 == 0 else (1, 0)
    cmd = f"""rfork en; cd {guest} || exit dir
for(f in /env/nervous_*) rm -f $f
nervous_multijit=1; nervous_gcstress=0; nervous_gcoffload=0
for(mode in {modes[0]} {modes[1]}){{
    nervous_loopjit=$mode; nervous_avljit=$mode
    for(entry in folds builds services){{
        echo group $mode $entry
        ./measure many.nvb $entry {p} {WAVES} >wave.log >[2=1] || {{cat wave.log;exit fail}}
        cat wave.log
    }}
}}"""
    lines = block(f"limb-{r}-{p}", [VZ, "-t", "100", cmd])
    for mode in modes:
        for name in JOBS:
            start = lines.index(f"group {mode} {name}") + 1
            end = next(i for i in range(start, len(lines)) if lines[i].startswith("totals "))
            read_block(lines[start:end+1], r, p, "on" if mode else "off", name)


def otp_block(r, p, guest):
    lines = block(f"otp-{r}-{p}", ["erl", "+S", f"{p}:{p}", "-noshell", "-pa", ".",
                                     "-eval", f"many:bench({p},{WAVES}),halt()."])
    for name in JOBS:
        read_block(lines, r, p, "otp", name)


def main(guest):
    if not re.fullmatch(r"/tmp/[a-zA-Z0-9_./-]+", guest) or ".." in guest:
        sys.exit("expected a private guest benchmark directory under /tmp")
    if not REPLAY:
        subprocess.run(["erlc", str(HERE / "many.erl")], check=True)
    for r, order in enumerate(itertools.permutations([1, 2, 4])):
        for p in order:
            print("round", r, "schedulers", p, flush=True)
            for run in ([guest_block, otp_block] if (r + (p == 4)) % 2 else [otp_block, guest_block]):
                run(r, p, guest)
    with open("paired.tsv", "w") as out:
        print("round p mode job median_ns raw waits gc dispatch steals native active migrated_resumes busiest_native"
              .replace(" ", "\t"), file=out)
        for row in sorted(ROWS):
            print(*row, sep="\t", file=out)
    for name in JOBS:
        for p in [1, 2, 4]:
            print(name, p, "ms (off on otp)",
                  *(round(statistics.median(row[4] for row in ROWS
                                           if row[1:4] == [p, mode, name]) / 1e6, 4)
                    for mode in ["off", "on", "otp"]))


if __name__ == "__main__":
    if len(sys.argv) != 2 or not __debug__:
        sys.exit("usage: python3 run.py /tmp/guest/directory | --summarize (assertions required)")
    main("/tmp/replay" if REPLAY else sys.argv[1])
