-module(manyrings).
-export([run/0, work/3]).
node_loop(Next) ->
    receive
        {token,H} -> Next ! {token,H+1}, node_loop(Next);
        stop -> Next ! stop, ok
    end.
build(0,Next) -> Next;
build(N,Next) -> build(N-1,spawn(fun() -> node_loop(Next) end)).
laps(Head,0,H) -> Head ! stop, receive stop -> H end;
laps(Head,N,H) ->
    Head ! {token,H},
    receive {token,V} -> laps(Head,N-1,V) end.
launch(0,_) -> ok;
launch(N,P) ->
    spawn(fun() -> P ! {done,laps(build(10,self()),5000,0)} end),
    launch(N-1,P).
collect(0,Sum) -> Sum;
collect(N,Sum) ->
    receive {done,50000} -> collect(N-1,Sum+50000); _ -> error(wrong_hops) end.
run() -> launch(8,self()), collect(8,0).
work(I,N,A) when I>N -> A;
work(I,N,A) -> work(I+1,N,A+(I*I) rem 7).
