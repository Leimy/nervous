-module(frame_bench).
-export([run/0]).

prime(N,D) when D*D > N -> 1;
prime(N,D) when N rem D =:= 0 -> 0;
prime(N,D) -> prime(N,D+1).
count(Lo,Hi,A) when Lo > Hi -> A;
count(Lo,Hi,A) -> count(Lo+1,Hi,A+prime(Lo,2)).
parity(N,D) -> N rem D.
short(Lo,Hi,A) when Lo > Hi -> A;
short(Lo,Hi,A) -> short(Lo+1,Hi,A+parity(Lo,2)).

trial(B,Name) ->
    {F,Expected} = case Name of
        prime -> {fun count/3,22044};
        parity -> {fun short/3,124999}
    end,
    {Us,Expected}=timer:tc(F,[2,250000,0]),
    io:format("~p ~p ~p ~p~n",[B,Name,Us,Expected]).
run() ->
    io:format("OTP ~s ~p schedulers ~p~n",[erlang:system_info(otp_release),
        erlang:system_info(emu_flavor),erlang:system_info(schedulers_online)]),
    lists:foreach(fun(B) ->
        Jobs = case B rem 2 of 0 -> [prime,parity]; 1 -> [parity,prime] end,
        lists:foreach(fun(J) -> trial(B,J) end,Jobs)
    end,lists:seq(0,24)).
