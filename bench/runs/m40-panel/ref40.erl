-module(ref40).
-export([run/1]).

readings(0,_,Xs) -> Xs;
readings(I,N,Xs) -> readings(I-1,N,[{I rem N,I*7}|Xs]).
digest([],Sum) -> Sum;
digest([{N,V}|Xs],Sum) -> digest(Xs,Sum+N*V).

count([],_,A) -> A;
count([{K,_}|Xs],C,A) ->
    if K=:=C -> count(Xs,C,A+1); true -> count(Xs,C,A) end.
count_all(0,_,Out) -> Out;
count_all(N,Xs,Out) ->
    Val=count(Xs,N-1,0),
    count_all(N-1,Xs,[{N,Val}|Out]).
sum([],_,A) -> A;
sum([{K,V}|Xs],C,A) ->
    if K=:=C -> sum(Xs,C,A+V); true -> sum(Xs,C,A) end.
sum_all(0,_,Out) -> Out;
sum_all(N,Xs,Out) ->
    Val=sum(Xs,N-1,0),
    sum_all(N-1,Xs,[{N,Val}|Out]).
squares([],_,A) -> A;
squares([{K,V}|Xs],C,A) ->
    if K=:=C -> squares(Xs,C,A+V*V); true -> squares(Xs,C,A) end.
squares_all(0,_,Out) -> Out;
squares_all(N,Xs,Out) ->
    Val=squares(Xs,N-1,0),
    squares_all(N-1,Xs,[{N,Val}|Out]).
high([],_,A) -> A;
high([{K,V}|Xs],C,A) ->
    if K=:=C -> high(Xs,C,A+(if V>420 -> 1; true -> 0 end)); true -> high(Xs,C,A) end.
high_all(0,_,Out) -> Out;
high_all(N,Xs,Out) ->
    Val=high(Xs,N-1,0),
    high_all(N-1,Xs,[{N,Val}|Out]).
low([],_,A) -> A;
low([{K,V}|Xs],C,A) ->
    if K=:=C -> low(Xs,C,A+(if V<100 -> 1; true -> 0 end)); true -> low(Xs,C,A) end.
low_all(0,_,Out) -> Out;
low_all(N,Xs,Out) ->
    Val=low(Xs,N-1,0),
    low_all(N-1,Xs,[{N,Val}|Out]).
panel(0,_,S) -> S;
panel(K,Xs,S) ->
    A=digest(count_all(4,Xs,[]),S),
    B=digest(sum_all(4,Xs,[]),A),
    C=digest(squares_all(4,Xs,[]),B),
    D=digest(high_all(4,Xs,[]),C),
    E=digest(low_all(4,Xs,[]),D),
    panel(K-1,Xs,E).
single(0,_,S) -> S;
single(K,Xs,S) -> single(K-1,Xs,digest(sum_all(16,Xs,[]),S)).

probe([],_,T) -> T;
probe([X|Xs],K,T) ->
    if X=:=K -> T; true -> probe(Xs,K,T+X*X) end.
search(0,_,Out) -> Out;
search(K,Xs,Out) -> V=probe(Xs,K,0),search(K-1,Xs,[V|Out]).
check([],_,T) -> T;
check([S|R],I,T) -> check(R,I+1,T+I*S).
shuffle(0,_,_,Xs) -> Xs;
shuffle(N,K,S,Xs) -> shuffle(N-1,(K*5+1) rem S,S,[K+1|Xs]).
batches(0,_,_,T) -> T;
batches(C,N,Xs,T) -> V=check(search(N,Xs,[]),1,0),batches(C-1,N,Xs,T+V).

serve(Xs,P,Seed,N) ->
    receive
        stop -> 0;
        Step ->
            K=(Seed+Step*5) rem 16+1,
            Result=if N=:=0 -> K; true -> check(search(K,Xs,[]),1,0) end,
            P ! Result,serve(Xs,P,Seed,N)
    end.
server() ->
    receive {P,Seed,N} ->
        Xs=if N=:=0 -> []; true -> shuffle(N,Seed rem N,N,[]) end,
        serve(Xs,P,Seed,N)
    end.
start(0,_,Peers) -> Peers;
start(I,Mode,Peers) ->
    Child=spawn(fun server/0),
    N=if Mode=/=1 -> Mode; I=<32 -> 0; I=<48 -> 16; I=<56 -> 64; true -> 128 end,
    Child ! {self(),I,N},
    start(I-1,Mode,[Child|Peers]).
issue([],_) -> 0;
issue([Child|More],I) -> Child ! I,issue(More,I).
answers(0,T) -> T;
answers(N,T) -> receive X -> answers(N-1,T+X) end.
requests(257,Peers,T) -> issue(Peers,stop),T;
requests(I,Peers,T) ->
    issue(Peers,I), V=answers(64,0),requests(I+1,Peers,T+V).
services(Mode) ->
    _=batches(3,128,shuffle(128,0,128,[]),0),
    requests(1,start(64,Mode,[]),0).

sum_rows([],Acc) -> Acc;
sum_rows([{A,B,C,D,E,F}|Rest],Acc) -> sum_rows(Rest,Acc+A+B+C+D+E+F).
produce(0,_,Out) -> Out;
produce(N,Rows,Out) ->
    Value=sum_rows(Rows,N),produce(N-1,Rows,[{N,Value}|Out]).
solve() ->
    Row={1,2,3,4,5,6},
    Peer=spawn(fun() -> receive Parent -> Parent ! ran end end),
    Peer ! self(),
    [{1,Value}|_]=produce(1000,[Row,Row,Row],[]),
    receive ran -> Value after 0 -> error(starved) end.

job(through_fair) -> solve();
job(light) -> batches(32,32,shuffle(32,0,32,[]),0);
job(heavy) -> batches(4,256,shuffle(256,0,256,[]),0);
job(combined) -> services(1);
job(echo_only) -> services(0);
job(small) -> single(96,readings(12,16,[]),0);
job(large) -> single(96,readings(96,16,[]),0);
job(panel_short) -> panel(72,readings(12,4,[]),0);
job(panel_long) -> panel(72,readings(96,4,[]),0);
job(N) -> panel(72,readings(N,4,[]),0).

trial(Job) ->
    P=self(),
    {Pid,M}=spawn_monitor(fun() ->
        Start=erlang:monotonic_time(nanosecond),
        Answer=job(Job),
        Time=erlang:monotonic_time(nanosecond)-Start,
        P ! {self(),Answer,Time}
    end),
    R=receive {Pid,A,T} -> {A,T}; {'DOWN',M,process,Pid,Why} -> error(Why) end,
    receive {'DOWN',M,process,Pid,normal} -> R end.
run(I0) ->
    jit=erlang:system_info(emu_flavor),
    1=erlang:system_info(schedulers_online),
    Jobs=[panel_short],
    [begin
        Order=case I rem 2 of 0 -> Jobs; 1 -> lists:reverse(Jobs) end,
        [begin
            Results=[trial(J)||_<-lists:seq(1,24)],
            [io:format("~B ~p ~B ~B~n",[I,J,A,T]) || {A,T}<-Results]
        end||J<-Order]
    end||I<-[I0]],ok.
