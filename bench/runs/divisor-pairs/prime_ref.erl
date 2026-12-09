-module(prime_ref).
-export([run/0]).

prime(N, D) when D*D > N -> 1;
prime(N, D) when N rem D =:= 0 -> 0;
prime(N, D) -> prime(N, D+1).

count(Lo, Hi, A) when Lo > Hi -> A;
count(Lo, Hi, A) -> count(Lo+1, Hi, A+prime(Lo, 2)).

sample(Round, {N, Expected}) ->
    Start = erlang:monotonic_time(nanosecond),
    Expected = count(2, N, 0),
    Elapsed = erlang:monotonic_time(nanosecond) - Start,
    io:format("~B ~B ~B ~B~n", [Round, N, Elapsed, Expected]).

run() ->
    io:format("OTP ~s ~p ~s schedulers ~B~n", [erlang:system_info(otp_release),
        erlang:system_info(emu_flavor), erlang:system_info(system_architecture),
        erlang:system_info(schedulers_online)]),
    Sizes = [{250000, 22044}, {1000000, 78498}],
    lists:foreach(fun(Round) ->
        Order = case Round rem 2 of 0 -> Sizes; 1 -> lists:reverse(Sizes) end,
        lists:foreach(fun(S) -> sample(Round, S) end, Order)
    end, lists:seq(0,12)).
