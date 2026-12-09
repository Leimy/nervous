-module(compare_ref).
-export([series/2, verify/1]).

grid(Bytes) ->
    Rows0 = binary:split(Bytes, <<"\n">>, [global]),
    Rows = case lists:last(Rows0) of
        <<>> -> lists:droplast(Rows0);
        _ -> Rows0
    end,
    [First|_] = Rows,
    W = byte_size(First),
    true = W > 0 andalso lists:all(fun(Row) -> W =:= byte_size(Row) end, Rows),
    {W, length(Rows), iolist_to_binary(Rows)}.

read_grid(Fd, Acc) ->
    case file:read(Fd, 4096) of
        {ok, Chunk} -> read_grid(Fd, [Chunk|Acc]);
        eof -> grid(iolist_to_binary(lists:reverse(Acc)))
    end.

search({W,H,_}=G) -> full:forest(G,W,H,0,0,[],0).

%% One fresh actor per job. Measure from spawn through its normal exit.
%% The caller opens the input before the clock just as rc redirects stdin.
trial(Job, G, Path) ->
    Ref = make_ref(),
    Owner = self(),
    Fd = case Job of
        forest -> {ok,Io} = file:open(Path,[read,binary]), Io;
        _ -> undefined
    end,
    try
        T = erlang:monotonic_time(nanosecond),
        {Pid,Mon} = spawn_monitor(fun() ->
            Value = case Job of
                prepared -> search(G);
                forest -> search(read_grid(Fd, []));
                sonar -> sonar_ref:main()
            end,
            Owner ! {Ref,Value}
        end),
        Value = receive
            {Ref,V} -> V;
            {'DOWN',Mon,process,Pid,Why} -> error({early_exit,Why})
        end,
        receive {'DOWN',Mon,process,Pid,normal} -> ok end,
        Ns = erlang:monotonic_time(nanosecond)-T,
        Expected = case Job of sonar -> {262144,264192}; _ -> 1242 end,
        Expected = Value,
        {Ns,Value}
    after
        case Fd of undefined -> ok; _ -> ok = file:close(Fd) end
    end.

series(Index, Path) ->
    jit = erlang:system_info(emu_flavor),
    1 = erlang:system_info(schedulers_online),
    {module,full} = code:ensure_loaded(full),
    {module,sonar_ref} = code:ensure_loaded(sonar_ref),
    {ok, Bytes} = file:read_file(Path),
    {141,141,_} = G = grid(Bytes),
    Orders = {{forest,prepared,sonar}, {prepared,sonar,forest}, {sonar,forest,prepared},
              {forest,sonar,prepared}, {sonar,prepared,forest}, {prepared,forest,sonar}},
    [begin
        Front = tuple_to_list(element(1 + max(0,R-1) rem 6, Orders)),
        Jobs = case Index of 1 -> Front; 2 -> lists:reverse(Front) end,
        [begin {Ns,A} = trial(J,G,Path),
               io:format("~B ~B ~s ~B ~w~n", [Index,R,J,Ns,A])
         end || J <- Jobs]
     end || R <- lists:seq(0,12)],
    ok.

verify(Path) ->
    {ok,B} = file:read_file(Path),
    {141,141,D} = G = grid(B),
    1316 = length([X || <<X:8>> <= D, X =:= $#]),
    {module,full} = code:ensure_loaded(full),
    {module,sonar_ref} = code:ensure_loaded(sonar_ref),
    1 = erlang:trace_pattern({full,get,3},true,[call_count]),
    1 = erlang:trace_pattern({full,tilted,5},true,[call_count]),
    1242 = search(G),
    {call_count,218181} = erlang:trace_info({full,get,3},call_count),
    {call_count,866586} = erlang:trace_info({full,tilted,5},call_count),
    {7,5} = sonar_ref:sample(),
    1 = erlang:trace_pattern({sonar_ref,scan,6},true,[call_count]),
    {262144,264192} = sonar_ref:main(),
    {call_count,522240} = erlang:trace_info({sonar_ref,scan,6},call_count),
    io:format("Forest: 1316 trees, 865270 tree pairs, 218181 grid lookups, 1242 squares~n"),
    io:format("Sonar: 512 readings, 1024 scans, 521216 nonempty scan iterations; sample 7/5, totals 262144/264192~n"),
    ok.
