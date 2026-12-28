%% Same incremental updates and callback work as the Nervous map cases.
-module(map_ref).
-export([run/2]).

key(X) when X rem 2 =:= 0 -> X;
key(X) -> {odd,X}.
fill(0,_,M) -> M;
fill(N,X,M) ->
    fill(N-1,(X*109+89) rem 4096,maps:put(key(X),X+(8192-N) div 4096,M)).
update(0,_,_,M) -> M;
update(N,Start,X,M) ->
    update(N-1,Start,(X*109+89) rem 1024,
           maps:put(X,5*X+(Start-N) div 1024,M)).
add(_,V,A) -> V+A.
reduce(_,0,A) -> A;
reduce(It,N,A) -> reduce(It,N-1,maps:fold(fun add/3,A,It)).
source(M,ordered) -> maps:iterator(M,ordered);
source(M,unordered) -> M.
task(spread,_) ->
    T=lists:foldl(fun(X,M)->maps:put((X*2654435761) rem 4294967296,3*X,M) end,#{},lists:seq(1,4096)),
    maps:size(T);
task(desc,_) ->
    T=lists:foldl(fun(X,M)->maps:put(-X,3*X,M) end,#{},lists:seq(1,4096)),
    maps:size(T);
task(mixed,Order) ->
    M=fill(8192,0,#{}),
    4096=maps:size(M),
    maps:fold(fun add/3,0,source(M,Order));
task(replace,Order) ->
    First=update(1024,1024,0,#{}),
    Last=update(4096,5120,0,First),
    1024=maps:size(Last),
    maps:fold(fun add/3,0,source(First,Order))+
    maps:fold(fun add/3,0,source(Last,Order));
task(Case,Order) ->
    N=case Case of asc->0; once->1; full->256 end,
    T=lists:foldl(fun(X,M)->maps:put(X,3*X,M) end,#{},lists:seq(1,4096)),
    4096=maps:size(T),
    reduce(source(T,Order),N,0).

run(Cases,Times) ->
    1=erlang:system_info(schedulers_online),
    jit=erlang:system_info(emu_flavor),
    lists:foreach(fun({Case,Order}) ->
        io:format("BEGIN ~s-~s~n",[Case,Order]),
        lists:foreach(fun(I) ->
            Parent=self(),
            {Pid,Ref}=spawn_monitor(fun()->
                T=erlang:monotonic_time(nanosecond),
                Answer=task(Case,Order),
                Elapsed=erlang:monotonic_time(nanosecond)-T,
                Parent!{self(),Answer,Elapsed}
            end),
            receive
                {Pid,A,Ns} -> io:format("~B ~B ~B~n",[I,A,Ns]);
                {'DOWN',Ref,process,Pid,Reason}->error(Reason)
            end,
            receive {'DOWN',Ref,process,Pid,normal}->ok end
        end,lists:seq(0,Times-1))
    end,Cases),
    io:format("COMPLETE~n").
