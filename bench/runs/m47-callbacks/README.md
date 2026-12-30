# M47. Two guarded callbacks in a shared loop

Arithmetic and allocating hash map callbacks can share `lists.foldl` without
leaving the second target on the interpreter for the life of the VM. This
is an extension of the opt-in multicore JIT. The scheduler and ordinary
launcher are unchanged. See the [JIT guide](../../../tools/jit/README.md#multicore-on-9front).

The tables below use ARM64. [Zombie on AMD64](amd64/README.md) repeated
the same comparison. With ordinary scheduling the map-first improvement
was 6.81x on zombie.

## Warmup order

The root runs a checked sum and a checked map build before the timer
starts. Reversing those two calls keeps total work unchanged. With
adaptive spawn placement and paired stealing enabled in a private driver,
the previous test gave a 5.63x gap. These eight new matched blocks use
the same executable with `nervous_callbackvariants=0` or `1`.

| Shared callbacks | Sum first, rounds/s | Map first, rounds/s | Peer p99, sum / map in us | Native reductions, sum / map |
|---|---:|---:|---:|---:|
| One | 230.8 | 45.0 | 4.88 / 20.79 | 97.09% / 2.69% |
| Two | 236.2 | 240.2 | 3.29 / 4.38 | 98.80% / 98.80% |

Both orders produced the same answers and 497,210,950 adjusted
reductions. Map first improved in all eight blocks. The additional
native block took 384 bytes from the ARM64 arena in either order.
The contended subset of peer p99 fell from 33.0 to 20.9 us with map
first. Small differences between the two warmup orders remain within
the variation seen across launches.

## Cold starts with two callbacks

All 384 cold starts, including 64-round runs and separate instrumented
launches, published both callbacks. No launch dropped below 98% native
coverage. The previous study had 74 below 10%. The table uses adaptive
placement plus pairing. The 64-round runs measure throughput only.

| Second parent | Rounds/s at 32 | Rounds/s at 64 | Peer p99 in us | Contended p99 in us |
|---|---:|---:|---:|---:|
| Persistent pairs | 243.8 | 261.0 | 2.50 | 16.08 |
| New pairs per batch | 236.0 | 230.7 | 4.79 | 21.00 |
| Shared server | 146.8 | 139.7 | 2.71 | 23.33 |
| Alternating | 216.3 | 239.1 | 3.38 | 17.58 |

All 832 launches passed the heartbeat, result, send count, reduction,
publication and lock ownership checks with no watchdog capture. Peer
p99 measures runnable delay. It cannot guarantee a completion time.
With new pairs and cold startup the peer took 56.7 ms on average with
adaptive placement and 34.4 ms with pairing alone. The JIT result
does not settle the scheduler choice.

## What the mixed test measures

A root releases four independent actors behind one barrier. The first
keeps eight client/server pairs alive for the run, with 128 verified
requests per pair per batch. The second keeps its own eight pairs
(`twins`), makes eight fresh pairs per batch (`renew`), uses eight
clients and one server (`shared`), or alternates services with compute
(`flip`). The third starts two folds and two new map builders per batch.
The last is a runnable peer doing 32 folds per batch. One round counts
one batch of each. Rate is the total round count divided by total
guest elapsed time from release until all four actors finish. The
peer runs until its own work finishes. Peer p99 measures the gap from
runnable yield to dispatch, sampled about once in eight in separate runs.
The busy column keeps samples with a local competitor. Probe_ms counts
gaps of at least 1 ms.

The test ran on six disposable 9vz ARM64 boots with the experimental
50 us Idle50 kernel, 10 vCPUs, 1 GiB, four schedulers, the usual
1,000-reduction quantum and the 3 s no-progress watchdog. The two
warmup orders use the same saved image. Odd and even blocks reverse
parent start order. Policies rotate in balanced order. Only the
benchmark harness enables experimental scheduler policies.

[Warmup comparison](orders.tsv) gives the sum/map rate ratio and
nearest-rank peer p99s. [All series](mixed.tsv) uses `single` for
the one-variant control, `control` for the two-variant warmup tests
and `map` for the same `renew` job with map first. Cold `mixed` and
`length` run 32 and 64 rounds without either warmup. The longer
series measures timing only.

## Check both callback orders from rc

From the project root on a supported 9front guest with `mk jit` built,
use the following commands. These run the same program on the regular
scheduler. The private timing driver replaces print with timestamps,
audits lock ownership and samples peer queueing separately.

```rc
mkdir -p /tmp/nervous || exit scratch
w=/tmp/nervous/callbacks-$pid
mkdir $w || exit dir
cat bench/runs/m47-multicore/many.nv bench/runs/m47-callbacks/families.inc >$w/work.nv
./nervous -L lib -c $w/work.nv >$w/work.nvb || exit compile
for(v in 0 1)for(f in sum_renew map_renew){
    echo $v $f
    nervous_gcstress=0 nervous_multijit=1 nervous_loopjit=1 nervous_callbackvariants=$v ./nervous-jit -p 4 -s -X $w/work.nvb $f 32 >/dev/null || exit check
}
rm $w/work.nv $w/work.nvb
rm $w
```

Look for two published callback sites, positive native map updates and
similar native reduction counts in both orders with variants on.
`mk jit-check` covers smaller deterministic cases, including changed
captures, collections and interpreter fallback.
