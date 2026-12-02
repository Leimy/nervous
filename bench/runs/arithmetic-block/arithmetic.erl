-module(arithmetic).
-export([run/1, work/3]).

work(I,N,A) when I > N -> A;
work(I,N,A) -> work(I+1,N,A+(I*I) rem 7).

run(N) ->
    Parent = self(),
    Pid = spawn(fun() -> Parent ! {self(), work(1,N,0)} end),
    receive {Pid, Answer} -> Answer end.
