-module(heap_ref).
-export([run/0]).

build_points(0, Acc) -> Acc;
build_points(N, Acc) -> build_points(N-1, [{N,N}|Acc]).

points([], Payload, Sum) -> {Payload, Sum};
points([{X,Y}|Rest], Payload, Sum) -> points(Rest, Payload, Sum+X+Y);
points([_|Rest], Payload, Sum) -> points(Rest, Payload, Sum).

peer() ->
    Pid = spawn(fun() -> receive Parent -> Parent ! ran end end),
    Pid ! self().

solve(heap_fair) ->
    peer(),
    [{1,1},{2,2}|_] = build_points(5000, []),
    receive ran -> 5000 after 0 -> error(starved) end;
solve(point_fair) ->
    Rows = build_points(5000, []),
    peer(),
    {{keep, <<"data">>}, Sum} = points(Rows, {keep, <<"data">>}, 0),
    receive ran -> Sum after 0 -> error(starved) end.

trial(Job, Round) ->
    Owner = self(),
    Start = erlang:monotonic_time(nanosecond),
    {Pid,M} = spawn_monitor(fun() -> Owner ! {self(),solve(Job)} end),
    Answer = receive {Pid,A} -> A; {'DOWN',M,process,Pid,Why} -> error(Why) end,
    receive {'DOWN',M,process,Pid,normal} -> ok end,
    Ns = erlang:monotonic_time(nanosecond)-Start,
    Answer = case Job of heap_fair -> 5000; point_fair -> 25005000 end,
    io:format("~B ~s ~B ~B~n",[Round,Job,Answer,Ns]).

run() ->
    [trial(J,R) || R <- lists:seq(0,24), J <- [heap_fair,point_fair]],
    ok.
