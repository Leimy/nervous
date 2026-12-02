-module(prime_bench).
-export([run/0,server/0,client/1]).
prime(N,D) when D*D > N -> 1;
prime(N,D) when N rem D =:= 0 -> 0;
prime(N,D) -> prime(N,D+1).
count(Lo,Hi,A) when Lo > Hi -> A;
count(Lo,Hi,A) -> count(Lo+1,Hi,A+prime(Lo,2)).
run() ->
    io:format("OTP ~s ~p schedulers ~p~n",[erlang:system_info(otp_release),erlang:system_info(emu_flavor),erlang:system_info(schedulers_online)]),
    lists:foreach(fun(B) ->
        {Us,22044}=timer:tc(fun() -> count(2,250000,0) end),
        io:format("~p ~p~n",[B,Us])
    end,lists:seq(0,12)).

compute() ->
    receive {Pid,Ref,Lo,Hi} ->
        Pid ! {Ref,count(Lo,Hi,0)}, compute()
    end.
serve(Sock,Actor) ->
    case gen_tcp:recv(Sock,10,30000) of
        {ok,<<1,1,Lo:32,Hi:32>>} ->
            Ref=make_ref(), Actor ! {self(),Ref,Lo,Hi},
            receive {Ref,N} -> ok=gen_tcp:send(Sock,<<1,2,Lo:32,N:32>>) end,
            serve(Sock,Actor);
        {error,closed} -> ok
    end.
server() ->
    {ok,L}=gen_tcp:listen(0,[binary,{ip,{127,0,0,1}},{active,false}]),
    {ok,Port}=inet:port(L), io:format("~p~n",[Port]),
    Actor=spawn_link(fun compute/0),
    lists:foreach(fun(_) -> {ok,S}=gen_tcp:accept(L,30000), serve(S,Actor), gen_tcp:close(S) end,lists:seq(0,12)),
    gen_tcp:close(L).
chunks(_,250001,50,Acc) -> Acc;
chunks(S,Lo,I,Acc) ->
    Hi=min(Lo+4999,250000),
    ok=gen_tcp:send(S,<<1,1,Lo:32,Hi:32>>),
    {ok,<<1,2,Lo:32,N:32>>}=gen_tcp:recv(S,10,30000),
    chunks(S,Hi+1,I+1,Acc+N).
client(Port) ->
    lists:foreach(fun(B) ->
        {Us,22044}=timer:tc(fun() ->
            {ok,S}=gen_tcp:connect({127,0,0,1},Port,[binary,{active,false}],30000),
            N=chunks(S,2,0,0), gen_tcp:close(S), N
        end),
        io:format("~p ~p~n",[B,Us])
    end,lists:seq(0,12)).
