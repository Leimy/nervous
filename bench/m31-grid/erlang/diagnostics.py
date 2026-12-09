"""Run beside the generated .nv stages; write three scratch-only Nervous probes."""
from pathlib import Path
bounds = Path("bounds.nv").read_text()
start = bounds.index("fn tilted(")
end = bounds.index("fn forest(",start)
# Bounds-only tilted never needs the grid itself. Keep the same arity and pass
# the height already available in forest through the same first argument slot.
hot = bounds[start:end].replace("bytegrid.height(grid)", "h").replace("tilted(grid,", "tilted(h,")
hoisted = bounds[:start]+hot+bounds[end:].replace("next = tilted(grid,", "next = tilted(height,")
Path("height.nv").write_text(hoisted)

full = Path("full.nv").read_text()
for stage in ("tagged","predicate"):
    helper = """
fn corner(${w, h, bytes}, x, y) when is_int(x) and is_int(y) and x >= 0 and x < w and y >= 0 and y < h and is_binary(bytes) {
    offset = y * w + x;
    <<_:offset/binary, byte:8, _/binary>> = bytes;
    RETURN
}
fn corner(_, _, _) { MISS }
"""
    code = full
    for x,y in [("ax - dy","ay + dx"),("bx - dy","by + dx")]:
        old = f"bytegrid.get(grid, {x}, {y}) == ${{'ok, $#}}"
        new = f"corner(grid, {x}, {y})"
        if stage == "tagged":
            new += " == ${'ok, $#}"
        assert code.count(old) == 1
        code = code.replace(old,new)
    helper = helper.replace("RETURN","${'ok, byte}" if stage=="tagged" else "byte == $#")
    helper = helper.replace("MISS","'none" if stage=="tagged" else "'false")
    Path(stage+".nv").write_text(code+helper)
