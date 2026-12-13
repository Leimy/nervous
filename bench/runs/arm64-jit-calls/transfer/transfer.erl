-module(transfer).
-export([run/0]).

prime(N,D) when D*D > N -> 1;
prime(N,D) when N rem D =:= 0 -> 0;
prime(N,D) -> prime(N,D+1).
count(Lo,Hi,A) when Lo > Hi -> A;
count(Lo,Hi,A) -> count(Lo+1,Hi,A+prime(Lo,2)).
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

height({_, H, _}) -> H.
get({W, H, Data}, X, Y) when is_integer(X), is_integer(Y),
                             X >= 0, X < W, Y >= 0, Y < H, is_binary(Data) ->
    {ok, binary:at(Data, Y * W + X)};
get(_, _, _) -> none.

tilted(_, _, _, [], Count) -> Count;
tilted(Grid, BX, BY, [{AX, AY} | Rest], Count) ->
    DX = BX - AX,
    DY = BY - AY,
    Next = case DX > 0 andalso AX >= DY andalso BY + DX < height(Grid) andalso get(Grid, AX - DY, AY + DX) =:= {ok, $#} andalso get(Grid, BX - DY, BY + DX) =:= {ok, $#} of true -> Count + 1; false -> Count end,
    tilted(Grid, BX, BY, Rest, Next).


corners(_,_,_,_,[],A) -> A;
corners(G,Y,H,X,[L|Rest],A) ->
    Bottom = Y + X - L,
    case Bottom >= H of
        true -> A;
        false ->
            Add = case get(G,L,Bottom) =:= {ok,$#} andalso get(G,X,Bottom) =:= {ok,$#} of
                      true -> 1; false -> 0
                  end,
            corners(G,Y,H,X,Rest,A+Add)
    end.

scan(_,_,H,_,H,_,A) -> A;
scan(G,W,H,W,Y,_,A) -> scan(G,W,H,0,Y+1,[],A);
scan(G,W,H,X,Y,Earlier,A) ->
    case get(G,X,Y) of
        {ok,$.} -> scan(G,W,H,X+1,Y,Earlier,A);
        {ok,$#} -> scan(G,W,H,X+1,Y,[X|Earlier],corners(G,Y,H,X,Earlier,A))
    end.

forest(_,_,_,H,_,H,_,_,A) -> A;
forest(G,D,W,H,W,Y,I,Earlier,A) -> forest(G,D,W,H,0,Y+1,I,Earlier,A);
forest(G,D,W,H,X,Y,I,Earlier,A) ->
    case binary:at(D,I) of
        $. -> forest(G,D,W,H,X+1,Y,I+1,Earlier,A);
        $# -> forest(G,D,W,H,X+1,Y,I+1,[{X,Y}|Earlier],tilted(G,X,Y,Earlier,A))
    end.

solve(count,_) -> count(2,250000,0);
solve(Job,Fd) ->
    {141,141,D} = G = read_grid(Fd,[]),
    case Job of
        main -> scan(G,141,141,0,0,[],0);
        part2 -> forest(G,D,141,141,0,0,0,[],0)
    end.

trial(Job,Round) ->
    Fd = case Job of
        count -> undefined;
        _ -> {ok,F} = file:open("forest.in",[read,binary]), F
    end,
    Owner = self(),
    Start = erlang:monotonic_time(nanosecond),
    {Pid,M} = spawn_monitor(fun() -> Owner ! {self(),solve(Job,Fd)} end),
    Answer = receive {Pid,A} -> A; {'DOWN',M,process,Pid,Why} -> error(Why) end,
    receive {'DOWN',M,process,Pid,normal} -> ok end,
    Ns = erlang:monotonic_time(nanosecond)-Start,
    Answer = case Job of count -> 22044; main -> 327; part2 -> 1242 end,
    case Fd of undefined -> ok; _ -> file:close(Fd) end,
    io:format("~B ~s ~B ~B~n",[Round,Job,Answer,Ns]).

run() ->
    io:format(standard_error,"OTP ~s ~p schedulers ~p~n",[erlang:system_info(otp_release),
        erlang:system_info(emu_flavor),erlang:system_info(schedulers_online)]),
    [trial(J,R) || R <- lists:seq(0,24), J <- [count,main,part2]],
    ok.
