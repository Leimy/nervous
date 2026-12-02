"""Randomize balanced AB and BA pairs in groups of four after warm-up."""
from random import Random
r = Random(7791)
print('runpair 0 base sender')
for k in range(15):
    orders = ['base sender', 'sender base'] * 2
    r.shuffle(orders)
    for j, order in enumerate(orders):
        print('runpair', 4*k+j+1, order)
