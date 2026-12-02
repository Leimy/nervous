-module(prime_profile).
-export([run/0]).

prime(N,D) when D*D > N -> 1;
prime(N,D) when N rem D =:= 0 -> 0;
prime(N,D) -> prime(N,D+1).
count(Lo,Hi,A) when Lo > Hi -> A;
count(Lo,Hi,A) -> count(Lo+1,Hi,A+prime(Lo,2)).

% Carry the continuation in arguments so no caller waits for a prime result.
flat(Lo,Hi,A) when Lo > Hi -> A;
flat(Lo,Hi,A) -> search(Lo,2,Lo+1,Hi,A).
search(N,D,Next,Hi,A) when D*D > N -> flat(Next,Hi,A+1);
search(N,D,Next,Hi,A) when N rem D =:= 0 -> flat(Next,Hi,A);
search(N,D,Next,Hi,A) -> search(N,D+1,Next,Hi,A).

parity(N,D) -> N rem D.
short(Lo,Hi,A) when Lo > Hi -> A;
short(Lo,Hi,A) -> short(Lo+1,Hi,A+parity(Lo,2)).
short_flat(Lo,Hi,A) when Lo > Hi -> A;
short_flat(Lo,Hi,A) -> short_flat(Lo+1,Hi,A+(Lo rem 2)).

trial(Block,Arm) ->
    {Fun,Expected} = case Arm of
        full_call -> {fun count/3,22044};
        full_inline -> {fun flat/3,22044};
        short_call -> {fun short/3,124999};
        short_inline -> {fun short_flat/3,124999}
    end,
    {Us,Expected} = timer:tc(Fun,[2,250000,0]),
    io:format("~p ~p ~p ~p~n",[Block,Arm,Us,Expected]).
run() ->
    io:format("OTP ~s ~p schedulers ~p~n",[erlang:system_info(otp_release),
        erlang:system_info(emu_flavor),erlang:system_info(schedulers_online)]),
    {ok,Data} = file:read_file("orders"),
    Orders = [[list_to_existing_atom(A) || A <- string:tokens(L," ")]
              || L <- string:tokens(binary_to_list(Data),"\n")],
    lists:foreach(fun({B,Arms}) -> lists:foreach(fun(A) -> trial(B,A) end,Arms) end,
                  lists:zip(lists:seq(0,length(Orders)),[hd(Orders)|Orders])).
