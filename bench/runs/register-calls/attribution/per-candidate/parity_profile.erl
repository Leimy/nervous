-module(parity_profile).
-export([run/0]).

parity(N,D) -> N rem D.
called(Lo,Hi,A) when Lo > Hi -> A;
called(Lo,Hi,A) -> called(Lo+1,Hi,A+parity(Lo,2)).
flat(Lo,Hi,A) when Lo > Hi -> A;
flat(Lo,Hi,A) -> flat(Lo+1,Hi,A+(Lo rem 2)).
outer(Lo,Hi,A) when Lo > Hi -> A;
outer(Lo,Hi,A) -> outer(Lo+1,Hi,A+1).

trial(B,Arm) ->
    {F,Expected} = case Arm of
        called -> {fun called/3,124999};
        flat -> {fun flat/3,124999};
        outer -> {fun outer/3,249999}
    end,
    {Us,Expected} = timer:tc(F,[2,250000,0]),
    io:format("~p ~p ~p ~p~n",[B,Arm,Us,Expected]).

run() ->
    io:format("OTP ~s ~p schedulers ~p~n",[erlang:system_info(otp_release),
        erlang:system_info(emu_flavor),erlang:system_info(schedulers_online)]),
    Orders = [[called,flat,outer],[outer,flat,called],[flat,outer,called],
              [called,outer,flat],[outer,called,flat],[flat,called,outer]],
    lists:foreach(fun(A) -> trial(0,A) end,hd(Orders)),
    lists:foreach(fun(B) ->
        lists:foreach(fun(A) -> trial(B,A) end,lists:nth(1+((B-1) rem 6),Orders))
    end,lists:seq(1,48)).
