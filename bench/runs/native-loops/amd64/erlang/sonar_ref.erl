-module(sonar_ref).
-export([main/0, sample/0]).

gain(X, Old) when X > Old -> 1;
gain(_, _) -> 0.

scan([], _, _, _, Singles, Windows) -> {Singles, Windows};
scan([X|Rest], A, B, C, Singles, Windows) ->
    scan(Rest, X, A, B, Singles + gain(X, A), Windows + gain(X, C)).

score([A,B,C|Rest]) -> scan(Rest, C, B, A, gain(B,A) + gain(C,B), 0);
score([A,B]) -> {gain(B,A), 0};
score(_) -> {0,0}.

readings(0, _, Acc) -> Acc;
readings(N, X, Acc) -> readings(N-1, (X*73+19) rem 1009, [X|Acc]).

repeat(0, _, Singles, Windows) -> {Singles, Windows};
repeat(N, Samples, Singles, Windows) ->
    {S,W} = score(Samples),
    repeat(N-1, Samples, Singles+S, Windows+W).

sample() -> score([199,200,208,210,200,207,240,269,260,263]).
main() -> repeat(1024, readings(512,17,[]), 0, 0).
