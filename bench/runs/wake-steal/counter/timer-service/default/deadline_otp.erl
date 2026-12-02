-module(deadline_otp).
-export([run/0]).

sample(0, _, Acc) -> lists:reverse(Acc);
sample(N, Delay, Acc) ->
    Start = erlang:monotonic_time(nanosecond),
    receive
        unexpected -> error(unexpected)
    after Delay ->
        Late = erlang:monotonic_time(nanosecond) - Start - Delay * 1000000,
        sample(N-1, Delay, [Late | Acc])
    end.

trial(Block, Delay) ->
    Parent = self(),
    Ps = [spawn_opt(fun() ->
             receive go ->
                 Parent ! {self(), I, sample(128, Delay, [])}
             end
         end, [{scheduler,I}, monitor]) || I <- lists:seq(1,4)],
    [P ! go || {P,_} <- Ps],
    Groups = [receive
         {P, I, Xs} ->
             receive {'DOWN',Ref,process,P,normal} -> {I,Xs} end;
         {'DOWN',Ref,process,P,R} -> error(R)
     after 10000 -> error(timeout)
     end || {P,Ref} <- Ps],
    io:put_chars([io_lib:format("~B ~B ~B ~B~n",[Block,Delay,I,X])
                  || {I,Xs} <- Groups, X <- Xs]).

run() ->
    4 = erlang:system_info(schedulers_online),
    io:format(standard_error,"~s~n~p~n",[erlang:system_info(system_version),erlang:system_info(emu_flavor)]),
    [begin
        Ds = case B rem 2 of 0 -> [2,20]; 1 -> [20,2] end,
        [trial(B,D) || D <- Ds]
     end || B <- lists:seq(0,12)],
    ok.
