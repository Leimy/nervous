# M29 build queue

**Accepted on arm64 and amd64.** Job `j000000004` completed the private system rebuild on zombie. Job `j000000007` passed the full Nervous suite there, and the full suite also passed on limb.

Run `mk all` from the project root on limb. Set `nqhost` to zombie’s reachable CPU address. The example uses its home LAN address. Run `init` once for a new persistent spool. With the existing `/usr/dave/nervous-jobs` spool, start at `submit`.

```rc
nqspool=$home/nervous-jobs
nqhost=192.168.1.6
rc queue/nq.rc init
id=`{rc queue/nq.rc submit sysbuild}
rc queue/nq.rc status $id
rc queue/nq.rc once
rc queue/nq.rc log $id
rc queue/nq.rc status $id
```

Use `serve` for continuous polling, or `once` to visit the currently visible jobs in ID order. The submitter may disconnect after receiving the ID. To run the Nervous regression suite, submit `nervous` from the git checkout. Submission snapshots the committed HEAD, records its hash, and publishes the job after the archive closes. The worker builds the archive in a fresh directory with `mk tests` before running `rc tests/run.rc`.

The rc client reserves a directory for each ID. Publication is a same-directory rename. The Nervous actor opens a dispatcher port per pass and waits for its exit message. The coordinator opens the spool's exclusive-use lock before starting. The dispatcher creates a persistent claim before calling rcpu. Each worker writes its completion to the coordinator through the authenticated CPU connection and renames it into place. Logs are readable while a job runs. A restart skips all claimed IDs. A claim without a result means the worker may still be running, may have completed, or may never have received the request. Check the worker and its recorded workspace before explicitly submitting a new job. The queue makes no power-loss durability guarantee beyond the spool file server's normal write semantics.

An interrupted submission can leave a reserved job directory containing a partial snapshot. The dispatcher ignores directories without a published `spec`. After confirming the submitter has exited, the operator can reclaim that directory.

## System rebuild

The worker creates a private checkout from zombie's local 9front git objects, adds private copies of its amd64 tools and libraries, then replaces the root in a per-job namespace. It checks markers at the source, library, binary and git destinations before starting the update. The checkout and bootstrap copies need disk space on zombie. The checkout starts at the installed repository's HEAD and sysupdate contacts the upstream configured by the stock script. Local uncommitted system edits are outside the checkout.

The job runs only `sysupdate`, `cd /sys/src`, `mk clean` and `mk all` in that namespace. Library makefiles can write directly to absolute archive paths during `mk all`, so this isolation is essential. The worker never requests an install, kernel deployment or hjfs configuration change. This namespace is intended for the trusted system source and toolchain. It is not a sandbox for arbitrary submitted commands. The queue accepts only its two fixed job kinds.

The worker cleans up a completed system checkout on either success or failure. Its base revision, last phase and build output are in the spool log. A failed Nervous run preserves its test scratch directory and logs the path. An interrupted job can leave a workspace behind. Spool history remains available across coordinator restarts.

## Regression

From a built checkout, run the focused regression with the following command.

```rc
rc tests/queue/run.rc `{pwd} /tmp/nervous-m29-test-$pid
```

The fixture substitutes the CPU transport in its own namespace and checks success, a worker-reported failure and an interrupted connection. A second coordinator pass must leave all three logs with one execution attempt apiece. It also checks exclusive coordinator access, concurrent submission, and a job arriving after the polling service has started.

## Guest acceptance, 2026-11-27

The full arm64 regression suite passed on limb, including the queue fixture. The persistent spool for the two-host run is `/usr/dave/nervous-jobs` on limb.

Job `j000000002` built committed Nervous revision `3164c111b889cc2f8cf0a37964acced788c79826` on zombie. Its regression run stopped in the automatic collector test. Running the same freshly built test directly reproduced the amd64 fault at PC `0x21e134`, in `nvtermatom` at `lib/value.c:293`. The failing binary is `/tmp/nervous-m29-nervous-730998/autotest.amd64` on zombie. The queue recorded a worker failure. See the follow-up below.

During job `j000000003`, the staged checkout updated from `13d3301f` to `d7e009b7` and rebuilt the private `lib9p.a` (SHA-1 `430621bd7c9a163fb81a864366123c4e93e7b9b1`). The live archive retained SHA-1 `d6fd1f6d6947a0eaf56eb234e6801324c8409421`. This run exposed a missing current-directory search path for a compiler build helper. The worker now uses zombie's stock `(/bin .)` inside the private namespace.

Job `j000000004` succeeded on zombie. The private checkout advanced to `d7e009b7866219fa6b2302941b939759ef2c2b68`, ran `mk clean` and `mk all`, and was removed after completion. Its 8,914-line log is in `/usr/dave/nervous-jobs/j000000004/log` on limb. Afterward, the live system still pointed to `13d3301fc5887ad9dd7f2f487fb55b850eff516b`. Checksums of the live `/amd64/lib/lib9p.a`, `/amd64/bin/rc` and `/sys/src/mkfile` matched their pre-build values.

## Atom lookup follow-up, 2026-11-28

The amd64 disassembly indexed the built-in name table using the full atom ID, losing the subtraction of the 2^32 base. The runtime now selects the table with the full ID and indexes it with the low 32 bits. The memory test checks names at both ends of the built-in table, the out-of-memory atom, and a dynamic atom.

Queued job `j000000005` on zombie built validation revision `097d8169aa7812150de5ecc20e807443d2dadf9a` and passed the automatic collector tests. The full limb suite passed, including the M29 queue fixture. The amd64 job subsequently failed in `tests/io/outputprobe.c`: setting the pipe length with `dirfwstat` returned `permission denied`. Its full log is on limb at `/usr/dave/nervous-jobs/j000000005/log`.

## Stdout probe follow-up, 2026-11-28

The June 2023 boot image on zombie predates 9front commit `bdddfd6b` (2023-10-01), which restored pipe buffer resizing. The older pipe device delegated wstat to `devwstat`, which unconditionally returned `Eperm`. The system source installed on disk contains the newer implementation.

The revised probe uses a private 9P sink. It checks the exact binary payload and withholds the write response until the peer reports progress. Drain explicitly releases the request. Close and DEL must flush the outstanding write. The separate broken-pipe and short-write cases still verify the error and byte count.

The full arm64 suite passed on limb. Queued job `j000000006` built validation revision `5bb43ba9eb69d9038bfa0e663cb7a3794e6aa02d` on zombie. All 16 stdout cases passed. The suite subsequently stopped in the separate supervised TCP whole-frame expiry probe at one scheduler in source mode, reporting zero original workers alive at zero milliseconds. Its log is `/usr/dave/nervous-jobs/j000000006/log` on limb. The TCP fixture is in `/tmp/nervous-m29-nervous-778204/scratch/nervous-cli-778368/supervised-tcp` on zombie.

## Whole-frame expiry follow-up, 2026-11-28

On zombie, libc uptime() requires 32 bytes from /dev/bintime, but the running kernel supplies 24. Two calls around a 100 ms sleep both returned -1 while fastticks advanced. The old probe consequently slept each absolute offset as a fresh delay. Its last 2600 ms sleep exceeded the two-second idle frame deadline on the active connection, and subtracting two failed clock readings produced the reported zero milliseconds.

Queued job `j000000007` (validation revision `b38b2c48795bc3b872be91ba1ea9a4c4f8cc05ec`) passed the full amd64 suite on zombie. The full arm64 suite also passed on limb. Across source and saved bytecode at one, two and four schedulers, the probe verified exactly one surviving original worker at 2600–2601 ms on zombie and 2600–2602 ms on limb. In a separate arm64 control run with a four-second server deadline, the probe correctly failed with four survivors at 2601 ms. The queued log is `/usr/dave/nervous-jobs/j000000007/log` on limb.
