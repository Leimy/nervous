"""Generate variants in the current directory. Arguments: Nervous example and Erlang template."""
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
erl = Path(sys.argv[2]).read_text()
start = source.index('    next = if dx > 0', source.index('fn tilted(grid'))
end = source.index('    tilted(grid, bx, by, rest, next)', start)
full = source[start:end]
bounds = 'dx > 0 and ax >= dy and by + dx < bytegrid.height(grid)'
first = "bytegrid.get(grid, ax - dy, ay + dx) == ${'ok, $#}"
erl_bounds = 'DX > 0 andalso AX >= DY andalso BY + DX < height(Grid)'
erl_first = erl_bounds + ' andalso get(Grid, AX - DY, AY + DX) =:= {ok, $#}'
for stage in ('pairs', 'bounds', 'first', 'full'):
    if stage == 'pairs':
        # Keep the chain walk and omit the unused geometry in both languages.
        nv = '    next = count + 1;\n'
        condition = 'true'
    elif stage == 'bounds':
        nv = f'    next = if {bounds} {{ count + 1 }} else {{ count }};\n'
        condition = erl_bounds
    elif stage == 'first':
        nv = f'    next = if {bounds} {{\n        if {first} {{ count + 1 }} else {{ count }}\n    }} else {{ count }};\n'
        condition = erl_first
    else:
        nv = full
        condition = erl_first + ' andalso get(Grid, BX - DY, BY + DX) =:= {ok, $#}'
    program = source[:start] + nv + source[end:]
    native = erl.replace('@STAGE@', stage).replace('@CHECK@', condition)
    if stage == 'pairs':
        program = program.replace('    dx = bx - ax;\n    dy = by - ay;\n', '')
        native = native.replace('    DX = BX - AX,\n    DY = BY - AY,\n', '')
        program = program.replace('${ax, ay, rest}', '${_, _, rest}')
        native = native.replace('{AX, AY, Rest}', '{_, _, Rest}').replace('height({_, H, _}) -> H.\n', '')
    Path(stage+'.nv').write_text(program)
    Path(stage+'.erl').write_text(native)
