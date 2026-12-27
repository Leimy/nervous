# Paired build evidence

Limb staged the same source archive on both workers within each job.
The base was Nervous `18562bc8` with the M46 working files overlaid.
Each worker ran `mk clean`, `mk tests` and `rc tests/run.rc`. Local fast
ticks exclude staging and log retrieval. All four results were on attempt
one and ended with the suite pass marker.

| Job | Worker | Build (s) | Suite (s) | Total (s) | Checks |
|---|---|---:|---:|---:|---:|
| 10 | Forge ARM64 | 0.528 | 117.989 | 118.517 | 592 |
| 10 | zombie AMD64 | 0.503 | 122.980 | 123.483 | 592 |
| 11 | Forge ARM64 | 0.748 | 120.581 | 121.329 | 592 |
| 11 | zombie AMD64 | 0.477 | 123.771 | 124.248 | 592 |

Job 10 returned incomplete before either build finished. A later collection
saved Forge's log while zombie was still running. A third retrieved both.

Job 11 used the final paired result paths. Its archive SHA-256 was
`7290fca7ded8fbc733ad5a6e49b0dc07b3f55162a1f21107e98b0867659669ba`.
After both submissions returned and status showed two running builds, the
operator stopped the laptop's Forge tunnel. Forge completed with no active
SSH receiver. Zombie ran detached from the submitting rcpu session.
After reconnecting, collection matched both remote logs, revisions and
digests. Resume returned the original serials 11 and 2. A new status query
showed the original attempt-one results.

To reproduce, follow [paired builds](../../../docs/jobs.md#paired-builds-from-limb)
with a fresh ID. Check both workers are running, close the submitting
session, then reconnect and collect. Repeat resume and status and compare
both receipts and results. Run this outside the ordinary suite to avoid
recursive builds.

## Forge sizing

A separate test used private 9front trees at `8dc821d7`, 2 GiB RAM
and one mk job per guest CPU. Both passes ran `mk clean` and `mk all`
in /sys/src with private libraries. No install or kernel targets ran.

| CPUs | Fresh tree (s) | Previously built tree (s) |
|---:|---:|---:|
| 18 | 41.683 | 41.501 |
| 36 | 44.422 | 45.581 |

Forge returned to 18 CPUs. This was one pair per condition in fixed
order with a reboot. All commands succeeded. The fresh 36-CPU Ghostscript
binary differed in size from the rebuild. The logs also differed by a
replacement of strtod.7 in the APE archive. These are timing results,
with no claim of reproducible binary output.

