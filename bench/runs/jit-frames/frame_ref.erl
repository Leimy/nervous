-module(frame_ref).
-export([run/0]).

sum_rows([], Acc) -> Acc;
sum_rows([{A,B,C,D,E,F}|Rest], Acc) ->
    sum_rows(Rest, Acc + A + B + C + D + E + F).

produce(0, _, Out) -> Out;
produce(N, Rows, Out) ->
    Value = sum_rows(Rows, N),
    produce(N-1, Rows, [{N,Value}|Out]).

solve() ->
    Row = {1,2,3,4,5,6},
    Peer = spawn(fun() -> receive Parent -> Parent ! ran end end),
    Peer ! self(),
    [{1,Value}|_] = produce(1000, [Row,Row,Row], []),
    receive ran -> Value after 0 -> error(starved) end.

trial(Round) ->
    Owner = self(),
    Start = erlang:monotonic_time(nanosecond),
    {Pid,M} = spawn_monitor(fun() -> Owner ! {self(),solve()} end),
    receive {Pid,64} -> ok; {'DOWN',M,process,Pid,Why} -> error(Why) end,
    receive {'DOWN',M,process,Pid,normal} -> ok end,
    Ns = erlang:monotonic_time(nanosecond)-Start,
    io:format("~B through_fair 64 ~B~n",[Round,Ns]).

run() ->
    [trial(R) || R <- lists:seq(0,24)],
    ok.
