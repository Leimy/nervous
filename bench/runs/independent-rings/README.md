# Independent token rings on limb and native OTP

Eight owners each build ten actors and circulate a token for 5,000 laps, drain their ring, and report 50,000 hops. Each run checks eight replies for a total of 400,000 counted forwards. The root and owners add protocol messages. Nervous counted 440,096 sends in total.

On the 10-core Apple M5, limb exposed ten vCPUs. Native Erlang/OTP 29.1.2 used the arm64 JIT. Each scheduler count had one warm-up and twelve measured trials. The six permutations of scheduler counts ran twice, reversing the order of the runtimes on alternate rounds. The runtimes ran sequentially. Times include ring creation, execution and drain. Startup and compilation are excluded. For each runtime, divide 400,000 by median elapsed seconds for hops per second.

| Normal schedulers | Nervous median ms | Erlang median ms |
|---:|---:|---:|
| 1 | 201 | 314.530 |
| 2 | 470 | 161.572 |
| 4 | 509.5 | 190.003 |

On limb, compile with `./nervous -c bench/runs/independent-rings/manyrings.nv > /tmp/manyrings.nvb` from the project root. Run `./nervous -s -p 4 -X /tmp/manyrings.nvb run`, substituting 1, 2 or 4. On the Mac, compile `erlc manyrings.erl` then run `erl +S 4:4 -noshell -eval '{module,manyrings}=code:ensure_loaded(manyrings),{T,400000}=timer:tc(manyrings,run,[]),io:format("~p us~n",[T]),halt().'`, changing both scheduler values together.

[Trials in microseconds](wall.tsv) include warm-up round zero and an additional host-observed clock spanning process launch through exit. The three stats files are from the last measured round. [Native instructions for the arithmetic loop](work-arm64.asm) were emitted separately with `+JDdump true`.
