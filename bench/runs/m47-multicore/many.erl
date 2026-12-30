-module(many).
-export([bench/2]).

add(Factor) -> fun(X,Total) -> Total + X*Factor end.
passes(_,_,0,T) -> T;
passes(Xs,F,N,T) -> passes(Xs,F,N-1,lists:foldl(F,T,Xs)).
key(I) -> (I * 2654435761) rem 4294967296.
found(T,I) ->
    V=3*I, V=maps:get(key(I),T), I.
server(_,_,0,T) -> T;
server(Xs,F,N,T) ->
    receive {request,P} ->
        A=lists:foldl(F,T,Xs),
        P ! {reply,A},
        server(Xs,F,N-1,A)
    end.
client(_,0,T) -> T;
client(P,N,T) ->
    P ! {request,self()},
    receive
        {reply,A} when A =:= T+98688 -> client(P,N-1,A);
        _ -> error(wrong_reply)
    end.
job(fold) -> passes(lists:seq(1,4096),add(3),16,0);
job(maps) ->
    T=lists:foldl(fun(X,M) -> maps:put(key(X),3*X,M) end,#{},lists:seq(1,4096)),
    4096=maps:size(T), 1=found(T,1), 4096=found(T,4096), 4096;
job(service) ->
    P=spawn(fun() -> server(lists:seq(1,256),add(3),128,0) end),
    client(P,128,0).
launch(0,_,_) -> ok;
launch(N,K,Parent) ->
    spawn(fun() -> Parent ! {done,job(K)} end),
    launch(N-1,K,Parent).
collect(0,_,S) -> S;
collect(N,E,S) ->
    receive {done,E} -> collect(N-1,E,S+E); _ -> error(bad_worker) end.
expected(fold) -> 402751488;
expected(maps) -> 4096;
expected(service) -> 12632064.
run(K) -> launch(16,K,self()), collect(16,expected(K),0).
bench(P,N) ->
    P=erlang:system_info(schedulers_online),
    jit=erlang:system_info(emu_flavor),
    lists:foreach(fun(K) ->
        lists:foreach(fun(I) ->
            T=erlang:monotonic_time(nanosecond),
            A=run(K),
            D=erlang:monotonic_time(nanosecond)-T,
            io:format("~w ~w ~w ~w ~w~n",[P,K,I,D,A])
        end, lists:seq(0,N-1))
    end, [fold,maps,service]).
