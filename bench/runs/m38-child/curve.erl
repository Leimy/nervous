-module(curve).
-export([run/0]).

samples(0, Xs) -> Xs;
samples(N, Xs) -> samples(N-1, [N|Xs]).

sqerr([], _, S) -> S;
sqerr([X|Rest], G, S) ->
    D=X-G, sqerr(Rest,G,S+D*D).

curve(0,_,_,Out) -> Out;
curve(G,Xs,Ys,Out) ->
    Score=sqerr(Xs,G,0),
    curve(G-1,Ys,Xs,[Score|Out]).

check([],_,Total) -> Total;
check([S|Rest],I,Total) -> check(Rest,I+1,Total+I*S).

fit(N) ->
    Xs=samples(N,[]), Ys=samples(N,[]),
    Peer=spawn(fun() -> receive Parent -> Parent ! ran end end),
    Peer ! self(),
    Scores=curve(512,Xs,Ys,[]),
    receive ran -> check(Scores,1,0) end.

trial({N,Expected},R) ->
    Parent=self(),
    {P,M}=spawn_monitor(fun() ->
        Start=erlang:monotonic_time(nanosecond),
        Answer=fit(N),
        Ns=erlang:monotonic_time(nanosecond)-Start,
        Parent ! {self(),Answer,Ns}
    end),
    receive
        {P,Expected,T} -> io:format("~B ~B ~B~n",[R,N,T]);
        {'DOWN',M,process,P,Reason} -> error(Reason)
    end,
    receive {'DOWN',M,process,P,normal} -> ok end.

run() ->
    jit=erlang:system_info(emu_flavor),
    1=erlang:system_info(schedulers_online),
    Jobs=[{75,1056605990400},{76,1067791283712},{128,1559605100544}],
    [begin
         Order=case R rem 2 of 0 -> Jobs; 1 -> lists:reverse(Jobs) end,
         [trial(K,R)||K<-Order]
     end || R <- lists:seq(0,263)],ok.
