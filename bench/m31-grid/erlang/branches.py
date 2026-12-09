"""Use three nested ifs to preserve evaluation order and expose direct integer branches."""
from pathlib import Path
condition = "dx > 0 and ax >= dy and by + dx < bytegrid.height(grid)"
for stage in ("bounds","full"):
    text = Path(stage+".nv").read_text()
    start = text.index("    next = if "+condition)
    end = text.index("    tilted(grid, bx, by, rest, next)",start)
    body = text[start:end].split(condition+" {",1)[1].rsplit("} else { count };",1)[0].strip()
    nested = ("    next = if dx > 0 {\n        if ax >= dy {\n"
              "            if by + dx < bytegrid.height(grid) {\n                "+
              body+"\n            } else { count }\n        } else { count }\n    } else { count };\n")
    Path(stage+"branch.nv").write_text(text[:start]+nested+text[end:])
