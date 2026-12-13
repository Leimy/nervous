-module(sonar_ref).
-export([run/0]).

gain(X, Old) -> if X > Old -> 1; true -> 0 end.
scan([], _, _, _, Singles, Windows) -> {Singles, Windows};
scan([X|Rest], A, B, C, Singles, Windows) ->
    scan(Rest, X, A, B, Singles + gain(X,A), Windows + gain(X,C)).

score([A,B,C|Rest]) -> scan(Rest,C,B,A,gain(B,A)+gain(C,B),0).
readings(0, _, Acc) -> Acc;
readings(N, X, Acc) -> readings(N-1, (X*73+19) rem 1009, [X|Acc]).
repeat(0, _, S, W) -> {S,W};
repeat(N, Rows, S, W) ->
    {A,B} = score(Rows),
    repeat(N-1, Rows, S+A, W+B).

trial(Round) ->
    Owner = self(),
    Start = erlang:monotonic_time(nanosecond),
    {Pid,M} = spawn_monitor(fun() ->
        Owner ! {self(),repeat(1024,readings(512,17,[]),0,0)}
    end),
    receive {Pid,{262144,264192}} -> ok; {'DOWN',M,process,Pid,Why} -> error(Why) end,
    receive {'DOWN',M,process,Pid,normal} -> ok end,
    Ns = erlang:monotonic_time(nanosecond)-Start,
    io:format("~B sonar 262144,264192 ~B~n",[Round,Ns]).

run() ->
    [trial(R) || R <- lists:seq(0,24)],
    ok.
