-module(native_runner).
-export([block/1, verify/0]).

trial(Grid, Stage, Want, Block) ->
    {module,Stage} = code:ensure_loaded(Stage),
    Parent = self(),
    {Pid,Ref} = spawn_monitor(fun() ->
        T = erlang:monotonic_time(nanosecond),
        Answer = Stage:forest(Grid,141,141,0,0,'end',0),
        Elapsed = erlang:monotonic_time(nanosecond) - T,
        Parent ! {self(),Elapsed,Answer}
    end),
    receive
        {Pid, Ns, Want} ->
            receive {'DOWN',Ref,process,Pid,normal} -> ok end,
            io:format("~p ~p ~p ~p~n",[Block,Stage,Ns,Want]);
        {Pid, _, Bad} -> error({wrong_answer,Stage,Bad});
        {'DOWN',Ref,process,Pid,Reason} -> error(Reason)
    end.

block(B) ->
    jit = erlang:system_info(emu_flavor),
    1 = erlang:system_info(schedulers_online),
    {ok,Bytes} = file:read_file("forest.bin"),
    19881 = byte_size(Bytes),
    Grid = {141,141,Bytes},
    Orders = {{pairs,bounds,full,first},{bounds,first,pairs,full},
              {first,full,bounds,pairs},{full,pairs,first,bounds}},
    Stages = tuple_to_list(element(1 + B rem 4,Orders)),
    Answers = #{pairs=>865270,bounds=>184875,first=>13425,full=>1242},
    %% Warm every stage on this VM before recording the matched block.
    [trial(Grid,S,maps:get(S,Answers),0) || S <- Stages],
    [trial(Grid,S,maps:get(S,Answers),B) || S <- Stages],
    ok.

verify() ->
    {module,full} = code:ensure_loaded(full),
    {ok,D} = file:read_file("forest.bin"),
    Trees = length([B || <<B:8>> <= D, B =:= $#]),
    1316 = Trees,
    1 = erlang:trace_pattern({full,get,3},true,[call_count]),
    1 = erlang:trace_pattern({full,tilted,5},true,[call_count]),
    1242 = full:forest({141,141,D},141,141,0,0,'end',0),
    {call_count,218181} = erlang:trace_info({full,get,3},call_count),
    {call_count,Visits} = erlang:trace_info({full,tilted,5},call_count),
    865270 = Visits - Trees,
    io:format("trees ~p pairs ~p lookups 218181 squares 1242~n",[Trees, Visits-Trees]).
