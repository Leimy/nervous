from pathlib import Path
# Keep the original fallback for row-map grids and all coordinates.
helper = """
fn corner(${w, h, rows}, x, y) when is_int(x) and is_int(y) and x >= 0 and x < w and y >= 0 and y < h and is_binary(rows) {
    offset = y * w + x;
    <<_:offset/binary, byte:8, _/binary>> = rows;
    RETURN
}
fn corner(grid, x, y) { FALLBACK }
"""
for kind in ('tagged', 'predicate'):
    s=Path('height.nv').read_text()
    for x,y in [('ax - dy','ay + dx'),('bx - dy','by + dx')]:
        call=f'bytegrid.get(grid, {x}, {y})'
        expr=call+" == ${'ok, $#}"
        assert s.count(expr)==1
        s=s.replace(expr, (expr if kind=='tagged' else call).replace('bytegrid.get(', 'corner('))
    tagged=kind=='tagged'
    s+=helper.replace('RETURN',"${'ok, byte}" if tagged else "byte == $#").replace('FALLBACK', "bytegrid.get(grid, x, y)"+("" if tagged else " == ${'ok, $#}"))
    Path(kind+'.nv').write_text(s)
