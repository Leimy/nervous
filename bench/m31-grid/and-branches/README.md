# Direct branches for conjunctions in Foggy Forest

Limb ran bytecode from the old and new compilers on the same arm64 executor. Both compiled the unchanged example and imported the same flat-grid library. The new compiler branches directly through each comparison in an `if` conjunction, including the three bounds checks and the two corner comparisons in `tilted`. Both modules returned 1,242 squares for the same 141×141 map.

| Timed interval | Before, median ms | After, median ms | Median paired saving | Faster pairs |
|---|---:|---:|---:|---:|
| Search with the grid already in memory | 334.43 | 266.66 | 20.32% | 12/12 |
| From the input device through the answer | 341.47 | 273.53 | 19.89% | 12/12 |

The prepared search fell from 50,639,993 reductions to 41,274,730. Both builds collected 384 times in every prepared run. The prepared-grid saving was 20.38% in before-first blocks and 15.46% in after-first blocks. The new bytecode won six of six in each order. Each host comparison used one scheduler. The fresh native macOS Erlang/OTP JIT median was 7.10 ms on the matched prepared search. The ratio went from 47.1× to 37.6×, closing 20.7% of the previous wall-time difference. The two environments differ in OS and virtualization. [Samples](limb.trials) · [OTP control](otp.trials) · [Audit](analysis.txt)

Across 12 blocks, each saved module ran first six times. Blocks alternated which runtime ran first and balanced the positions of the two guest intervals. The input interval includes the normal reader actor and grid construction. VM startup, compilation and result printing are outside both guest timers. The native runner warms its stages in each fresh VM. One warmup block on limb is excluded.

The [earlier nested-if control](../erlang/README.md) rewrote only the bounds condition in scratch. This compiler change also simplifies the corner condition and applies when compiling the imported library. The measurements here cover their combined effect. In value position, conjunctions continue to return boolean atoms. Direct branches preserve evaluation order, short-circuiting, strict boolean errors, and the scope of bindings made on conditional paths. [Bytecode excerpts](shape.txt) · [Validation](validation.txt)

## Reproduction

1. Build the prior compiler at commit `ff1f300c21bee494f10ec2148819392d795533a1` and the changed compiler. Use each with `-L lib -c examples/foggy_forest.nv` on the same sources and save the outputs as `before.nvb` and `after.nvb` in a private guest scratch directory. Check the modules and inputs against [the hashes](hashes).
2. Follow the [prepared-grid setup](../erlang/README.md) for `forest.bin` and the native control. Put the original map in guest scratch as `grid.in`. Use the setup script through the timer link step (before its four-stage compile loop), with a single built tree for all timed runs. Place [block.rc](block.rc) in guest scratch.
3. On the Mac, run `python3 compare.py GUEST_SCRATCH NATIVE_SCRATCH OUTPUT_DIR` with an existing fresh output directory. Run `python3 audit.py` beside the resulting trial files. The guest wrapper checks every answer and records elapsed nanoseconds, reductions and collections.
