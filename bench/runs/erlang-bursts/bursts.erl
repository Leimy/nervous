-module(bursts).
-export([trial/1]).
now_ns() -> erlang:monotonic_time(nanosecond).
node_loop(Next) ->
    receive {token,H} -> Next ! {token,H+1}, node_loop(Next);
            stop -> Next ! stop end.
chain(0,P) -> P;
chain(N,P) -> chain(N-1,spawn_link(fun() -> node_loop(P) end)).
laps(_,0,H) -> H;
laps(P,N,H) -> P ! {token,H}, receive {token,X} -> laps(P,N-1,X) end.
serve(Parent,Id,Head,Marks) ->
    receive
        {go,B,N} ->
            Start=now_ns(), H=laps(Head,N,0),
            Parent ! {done,B,H}, serve(Parent,Id,Head,[{B,Start}|Marks]);
        quit -> Head ! stop, receive stop -> Parent ! {marks,Id,Marks} end
    end.
owner(Parent,Id) -> H=chain(10,self()), Parent ! ready, serve(Parent,Id,H,[]).
release([],_,_) -> [];
release([{I,P}|T],B,N) ->
    S=now_ns(), P ! {go,B,N}, [{I,S}|release(T,B,N)].
collect(0,_,_) -> ok;
collect(K,B,H) -> receive {done,B,H} -> collect(K-1,B,H); X -> error({bad_reply,X}) end.
rounds(_,0,_,Acc) -> Acc;
rounds(P,B,N,Acc) ->
    A=now_ns(), receive after 40 -> ok end,
    S=release(P,B,N), collect(8,B,N*10), E=now_ns(),
    rounds(P,B-1,N,[{B,A,S,E}|Acc]).
trial(N) ->
    4=erlang:system_info(schedulers_online), Parent=self(),
    P=[{I,spawn_link(fun() -> owner(Parent,I) end)} || I <- lists:seq(8,1,-1)],
    [receive ready -> ok end || _ <- P],
    Samples=rounds(P,13,N,[]),
    [Pid ! quit || {_,Pid} <- P],
    M=maps:from_list([receive {marks,I,V} -> {I,maps:from_list(V)} end || _ <- P]),
    [begin
        [{_,Release}|_]=S,
        [begin T=maps:get(B,maps:get(I,M)), true=(Release=<Sent andalso Sent=<T andalso T=<E),
               io:format("~B ~B ~B ~B ~B ~B ~B~n",[B,I,A,Release,Sent,T,E]) end || {I,Sent} <- S]
     end || {B,A,S,E} <- Samples], ok.
