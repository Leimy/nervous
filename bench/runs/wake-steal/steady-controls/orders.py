"""Print rc calls in balanced five-treatment crossover order."""
from random import Random
from sys import argv

modes = ['base', 'stamp', 'check', 'gate', 'sender']
rng = Random(4709)
cycles = {'timing': 6, 'counts': 2}
kind = argv[1]
print('runblock 0', *modes)
block = 0
for _ in range(cycles[kind]):
    orders = []
    for row in range(5):
        seq = [modes[(row + offset) % 5] for offset in [0, 1, 4, 2, 3]]
        orders.extend((seq, seq[::-1]))
    rng.shuffle(orders)
    for seq in orders:
        block += 1
        print('runblock', block, *seq)
