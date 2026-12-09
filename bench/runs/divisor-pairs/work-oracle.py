#!/usr/bin/env python3
"""Predict answers and reductions of the frozen count/prime module using a sieve."""
from array import array
from math import isqrt


def smallest_factors(limit):
    factors = array("I", range(limit + 1))
    for d in range(2, isqrt(limit) + 1):
        if factors[d] == d:
            for multiple in range(d * d, limit + 1, d):
                if factors[multiple] == multiple:
                    factors[multiple] = d
    return factors


def oracle(limit, factors):
    primes = continuing = certain_misses = 0
    for n in range(2, limit + 1):
        divisor = factors[n]
        if divisor == n:
            primes += 1
            stop = isqrt(n) + 1   # first failed square bound
        else:
            stop = divisor        # first successful divisibility test
        continuing += stop - 2   # d=2,...,stop-1 miss, increment and recur
        if n % 2:
            certain_misses += (stop - 1) // 2  # even divisors in that interval
    candidates = limit - 1
    composite = candidates - primes
    visits = continuing + composite
    # count has 5 initial instructions and 5 charges on its terminal edge.
    # Each candidate pays 10 for count's outer iteration and 2 callee entry
    # loads. Each continuing divisor costs 7 bytecode reductions, a composite
    # terminal edge costs 9, and a failed square bound costs 6. Each testeq
    # visits one term. Eight visits cost one additional reduction.
    reds = 10 + 12*candidates + 7*continuing + 9*composite + 6*primes + visits//8
    return primes, composite, continuing, visits, certain_misses, reds


if __name__ == "__main__":
    factors = smallest_factors(1_000_000)
    print("limit primes composites continuing equality_visits guaranteed_even_misses reductions")
    for limit in (250_000, 1_000_000):
        print(limit, *oracle(limit, factors))
