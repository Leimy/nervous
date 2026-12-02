"""Extract the same integer dispatch loop for the 7c versus GCC control.

Run on a host copy of the measured sources. Output is a new scratch directory
with the same relative include paths as the original files.
"""
from pathlib import Path
import argparse
import shutil

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("source", type=Path)
parser.add_argument("scratch", type=Path)
args = parser.parse_args()
source = (args.source / "lib/exec.c").read_text()
start = source.index("static uvlong\nsmallrun(")
end = source.index("static int\nrun(", start)
pc = source[source.index("static ulong\ncurpc"):source.index("static int\nstackcap")]
includes = source[:source.index("/*")]
loop = source[start:end].replace("static uvlong", "uvlong", 1)
test_exec = source[:start] + "uvlong smallrun(NvExec *, NvFunc *, NvTerm *, uvlong);\n\n" + source[end:]
atoms = "static NvTerm cachedtrue, cachedfalse, cachedok, cachedundefined;"
assert atoms in test_exec
args.scratch.mkdir()
lib = args.scratch / "lib"
lib.mkdir()
shutil.copytree(args.source / "include", args.scratch / "include")
(lib / "local-test.c").write_text(includes + "extern NvTerm cachedtrue, cachedfalse;\n" + pc + loop)
(lib / "exec-test.c").write_text(test_exec.replace(atoms, "NvTerm cachedtrue, cachedfalse;\nstatic NvTerm cachedok, cachedundefined;"))
