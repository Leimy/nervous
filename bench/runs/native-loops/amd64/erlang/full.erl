-module(full).
-export([forest/7]).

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

forest(_, _, H, _, H, _, Count) -> Count;
forest(Grid, W, H, W, Y, Earlier, Count) ->
    forest(Grid, W, H, 0, Y + 1, Earlier, Count);
forest(Grid, W, H, X, Y, Earlier, Count) ->
    case get(Grid, X, Y) of
        {ok, $.} -> forest(Grid, W, H, X + 1, Y, Earlier, Count);
        {ok, $#} ->
            Next = tilted(Grid, X, Y, Earlier, Count),
            forest(Grid, W, H, X + 1, Y, [{X, Y} | Earlier], Next)
    end.
