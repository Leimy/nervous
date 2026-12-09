from pathlib import Path
import sys
original = Path(sys.argv[1]).read_text()
for name in ('stock', 'height', 'pattern', 'both'):
    source = original
    def replace(a, b):
        global source
        assert source.count(a) == 1, a
        source = source.replace(a, b)
    if name in ('height', 'both'):
        replace('fn tilted(_, _, _, [], count)', 'fn tilted(_, _, _, _, [], count)')
        replace('fn tilted(grid, bx, by, [', 'fn tilted(grid, h, bx, by, [')
        replace('by + dx < bytegrid.height(grid)', 'by + dx < h')
        replace('tilted(grid, bx, by, rest, next)', 'tilted(grid, h, bx, by, rest, next)')
        replace('tilted(grid, x, y, earlier, count)', 'tilted(grid, height, x, y, earlier, count)')
    if name in ('pattern', 'both'):
        for x in ('ax - dy, ay + dx', 'bx - dy, by + dx'):
            call = 'bytegrid.get(grid, '+x+')'
            replace(call+" == ${'ok, $#}", "(match "+call+" { ${'ok, $#} => 'true; _ => 'false })")
    Path(name+'.nv').write_text(source)
