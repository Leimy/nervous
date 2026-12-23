%% The same walk order as examples/foggy_forest.nv, including the
%% short-circuit tests and the row-major earlier-tree list.
-module(darwin_ref).
-export([run/3]).

prime(N, D) when D*D > N -> 1;
prime(N, D) when N rem D =:= 0 -> 0;
prime(N, D) -> prime(N, D+1).
count(I, Hi, Acc) when I > Hi -> Acc;
count(I, Hi, Acc) -> count(I+1, Hi, Acc+prime(I, 2)).

get({W,H,Data},X,Y) when X>=0,X<W,Y>=0,Y<H -> {ok,binary:at(Data,Y*W+X)};
get(_,_,_) -> none.
corners(_,_,_,_,[],C) -> C;
corners(G,Y,H,X,[L|Ls],C) ->
    Bottom=Y+X-L,
    if Bottom>=H -> C;
       true ->
           Add=case get(G,L,Bottom) =:= {ok,$#} andalso get(G,X,Bottom) =:= {ok,$#} of
                   true -> 1; false -> 0 end,
           corners(G,Y,H,X,Ls,C+Add)
    end.
scan(_,_,H,_,H,_,C) -> C;
scan(G,W,H,W,Y,_,C) -> scan(G,W,H,0,Y+1,[],C);
scan(G,W,H,X,Y,Earlier,C) ->
    case get(G,X,Y) of
        {ok,$.} -> scan(G,W,H,X+1,Y,Earlier,C);
        {ok,$#} -> scan(G,W,H,X+1,Y,[X|Earlier],corners(G,Y,H,X,Earlier,C))
    end.

tilted(_,_,_,[],C) -> C;
tilted(G,X,Y,[{A,B}|Rest],C) ->
    DX=X-A, DY=Y-B,
    Next=case DX>0 andalso A>=DY andalso Y+DX<element(2,G) andalso
              get(G,A-DY,B+DX) =:= {ok,$#} andalso get(G,X-DY,Y+DX) =:= {ok,$#} of
             true -> C+1; false -> C end,
    tilted(G,X,Y,Rest,Next).
forest(_,_,_,H,_,H,_,_,C) -> C;
forest(G,D,W,H,W,Y,I,E,C) -> forest(G,D,W,H,0,Y+1,I,E,C);
forest(G,D,W,H,X,Y,I,E,C) ->
    case binary:at(D,I) of
        $. -> forest(G,D,W,H,X+1,Y,I+1,E,C);
        $# -> forest(G,D,W,H,X+1,Y,I+1,[{X,Y}|E],tilted(G,X,Y,E,C))
    end.
grid(Path) ->
    {ok,B}=file:read_file(Path),
    Rows=binary:split(B,<<"\n">>,[global,trim]),
    W=byte_size(hd(Rows)),
    true=lists:all(fun(R)-> byte_size(R)=:=W end,Rows),
    {W,length(Rows),iolist_to_binary(Rows)}.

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

task(arithmetic,N) ->
    Me=self(),
    P=spawn(fun()->Me!{self(),manyrings:work(1,N,0)} end),
    receive {P,Sum}->Sum end;
task(prime,N) -> count(2,N,0);
task(ring,_) -> laps(build(10,self()),40000,0);
task(rings,_) -> manyrings:run();
task(one,Path) -> {W,H,_}=G=grid(Path),scan(G,W,H,0,0,[],0);
task(two,Path) -> {W,H,D}=G=grid(Path),forest(G,D,W,H,0,0,0,[],0).

run(Name,Arg,Times) ->
    1=erlang:system_info(schedulers_online),
    jit=erlang:system_info(emu_flavor),
    lists:foreach(fun(I) ->
        Owner=self(),
        {Pid,Ref}=spawn_monitor(fun()->
            T=erlang:monotonic_time(nanosecond),
            Answer=task(Name,Arg),
            Elapsed=erlang:monotonic_time(nanosecond)-T,
            Owner!{self(),Answer,Elapsed}
        end),
        receive
            {Pid,A,Ns} -> io:format("~B ~B ~B~n",[I,A,Ns]);
            {'DOWN',Ref,process,Pid,Reason}->error(Reason)
        end,
        receive {'DOWN',Ref,process,Pid,normal}->ok end
    end,lists:seq(0,Times-1)).
