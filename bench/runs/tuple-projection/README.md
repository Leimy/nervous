# Tuple pattern captures

A new variable in a tuple pattern now binds the register written by `getelem`. Repeated or already-bound names still compare for equality. Wildcard tuple fields still skip extraction. Existing saved bytecode runs as before. Recompiling source removes a move and a temporary register for each eligible capture.

## Measurements

Two matched series ran on each machine, with one scheduler, fixed inputs and fresh processes. Each workload ran all four combinations of the stock and experimental tuple/list interpreters with stock and optimized saved bytecode. The four combinations rotated through each timing position. Limb used 16 measured rounds per series and zombie used 12. Times below are for the stock interpreter, with only the compiled module changed. Percentages are medians of within-round elapsed-time changes.

| Workload | Limb, elapsed time saved | Zombie, elapsed time saved | Reductions saved per run |
|---|---:|---:|---:|
| Hill Climbing, 64×64 AVL | 12.1–12.3% | 12.1–12.6% | 1,988,866 |
| Foggy Forest, Day 3 part 2 | 5.6–5.8% | | 3,074,907 |
| Ring, 200,000 hops | 1.6–1.7% | 0.3–1.3% | 220,002 |

Every measured run checked its answer. Hill returned `{126, 63}` and collections fell from 567 to 563. Forest returned 1,242 and collections stayed at 2,053. The Forest input stayed on limb. Both systems compiled byte-identical saved modules. The stock and optimized compilers' modules also ran under both runtimes and passed focused matching, selective receive and forced-GC checks.

The 70-million-iteration arithmetic control lost only three reductions and kept the same `work` loop. Moving two self-moves from immediately before its call to immediately after it changed elapsed time from 86.24 to 76.21 ms on limb. Both controls executed the same total number of instructions and had identical frame sizes. Across 560,000 scheduler quanta, that change moved the resumption point from the multiplication to the subsequent addition. The multiply and remainder then ran in the fast interpreter. Its timing therefore measures sensitivity to quantum position as well as compiler output.

With Python 3, run `python3 audit.py limb.trials` and `python3 audit.py --public zombie.trials` in this directory. Repeat with the corresponding `-repeat.trials` files. The columns identify the round, workload, executor, compiler, elapsed nanoseconds, reductions, collections and answer. Round zero is warmup. The direct code-generation regression is part of `tests/pattern/bctest.c`. The ordinary suite also runs the source and saved versions of `tests/pattern/tuple-projection.nv` under ordinary and forced collection.
