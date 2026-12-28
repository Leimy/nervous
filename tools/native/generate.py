#!/usr/bin/env python3
"""Generate a prelinked C registry from the output of nervous -b."""

import argparse
from pathlib import Path
import re
import sys
from tempfile import NamedTemporaryFile

sys.dont_write_bytecode = True

from derive import Compiler, Function, HEADER, TooLarge


# Symbolic spelling and arity from nvdisasm and nvread.
OPERANDS = {
    op: count
    for count, ops in enumerate((
        "nop recvtake guardend",
        "jump return fail self makeref recvwait exit guard recvdeadline recvwaitdeadline "
        "listnil binalloc binremget binend",
        "binjoin floatbits bitsfloat recur loadk move tailcall recvbegin recvnext demonitor "
        "monitor print eprint bintestbinary binskip arm_deadline clear_deadline",
        "guardlt guardle guardgt guardge guardeq guardne "
        "testlt testle testgt testge tailapply termcmp eqpair cons testlist listget tuple call testatom testint "
        "testfloat testeq testarity getelem add sub mul div rem lt le gt ge send spawn "
        "spawn_monitor istype binappend binintget binbinget hput hget hremove hslot",
        "closure apply binbyteat callregs binappint binappbin",
    ))
    for op in ops.split()
}
IDENT = r"[A-Za-z_][A-Za-z_0-9]*"
# Lifted functions have compiler-generated names in the linked image.
FUNCNAME = rf"(?:{IDENT}(?:\.{IDENT})?|\$lambda[0-9]+)"


def uint(text):
    if not re.fullmatch(r"[0-9]+", text):
        raise ValueError("expected unsigned decimal operand")
    value = int(text)
    if value > 0x7fffffff:
        raise ValueError("operand out of range")
    return value


def constant(kind, value):
    if kind == "int" and re.fullmatch(r"-?[0-9]+", value):
        number = int(value)
        if -(1 << 63) <= number < 1 << 63:
            return kind, number
    if kind == "float" and re.fullmatch(r"[0-9a-f]{16}", value):
        bits = int(value, 16)
        if (bits >> 52) & 0x7ff != 0x7ff:
            return kind, bits
    if kind in ("atom", "func") and re.fullmatch(FUNCNAME if kind == "func" else IDENT, value):
        return kind, value
    raise ValueError("invalid constant")


def read_image(path):
    """Read canonical assembly. Nervous supplies operand and control-flow verification."""
    with path.open(encoding="ascii") as f:
        if f.readline().rstrip("\n") != "module":
            raise ValueError(f"{path}: expected module")
        pool, functions = [], []
        name, code = None, []
        for line_no, line in enumerate(f, 2):
            fields = line.split()
            try:
                if name is None:
                    if len(fields) == 3 and fields[0] == "const" and not functions:
                        pool.append(constant(*fields[1:]))
                    elif len(fields) == 3 and fields[0] == "func" and re.fullmatch(FUNCNAME, fields[1]):
                        name, nreg, code = fields[1], uint(fields[2]), []
                        if not 1 <= nreg <= 256:
                            raise ValueError("bad register count")
                    else:
                        raise ValueError("expected a function or constant declaration")
                elif fields == ["end"]:
                    if not code:
                        raise ValueError("empty function")
                    functions.append(Function(name, len(functions), nreg, tuple(code)))
                    name = None
                else:
                    if len(fields) < 2 or fields[0] != f"{len(code)}:":
                        raise ValueError("expected contiguous instruction label")
                    op = fields[1]
                    if op not in OPERANDS or len(fields) != OPERANDS[op]+2:
                        raise ValueError(f"unknown opcode or wrong operand count: {op}")
                    code.append((op, tuple(uint(s) for s in fields[2:])))
            except ValueError as error:
                raise ValueError(f"{path}:{line_no}: {error}") from error
    if name is not None or not functions:
        raise ValueError(f"{path}: incomplete module")
    return pool, functions


def lower(pool, functions, number):
    # nvfuncindex resolves duplicate names to the first function in the image.
    by_name = {}
    for f in functions:
        by_name.setdefault(f.name, f)
    for f in functions:
        edges = {args for op, args in f.code if op == "recur"}
        if len(edges) != 1:
            continue
        entry, arity = edges.pop()
        if entry >= len(f.code) or arity < 1 or arity >= f.nreg or f.code[entry][0] != "testlist":
            continue
        compiler = Compiler(pool, by_name, f, entry, arity, f"nvloop_{number}_{f.index}")
        try:
            result = compiler.generate()
        except (TooLarge, RecursionError):
            continue
        if result is not None:
            yield result


def array(decl, elements, empty="{0}"):
    return f"{decl}[] = {{\n" + ",\n".join(elements or [empty]) + "\n};\n"


def c_constant(item):
    kind, value = item
    if kind in ("int", "float"):
        return f"{{K{kind}, 0x{value % (1<<64):x}ULL, nil}}"
    return f'{{K{kind}, 0, "{value}"}}'


def image_pairs(paths, grid):
    for path in paths:
        original = read_image(path)
        candidate = path.with_name(path.name + ".grid")
        if grid and candidate.exists():
            updated = read_image(candidate)
            if updated != original:
                # Require identical generated leaves, including inlined helpers.
                def leaves(image):
                    return {d["function_index"]: (c, d) for c, d in lower(*image, 0)}
                before, after = leaves(original), leaves(updated)
                if (original[0] == updated[0] and
                    [f.name for f in original[1]] == [f.name for f in updated[1]] and
                    all(after.get(i) == leaf for i, leaf in before.items())):
                    yield path, original, True, True
                    yield candidate, updated, True, False
                    continue
        yield path, original, False, False


def c_opcode(op):
    # spawn_monitor, arm_deadline and clear_deadline lose their underscores.
    return "O" + op.replace("_", "")


def generate(paths, output, grid=False):
    output.write(HEADER)
    # The native oracle recompiles the pack with this table enabled. Index
    # by the same C enums used below, independent of the selected programs.
    output.write("#ifdef NV_NATIVE_CHECK\nchar *nvopcodecheck[Nopcode] = {\n")
    for op, arity in OPERANDS.items():
        operands = "".join(f" {i+1}" for i in range(arity))
        output.write(f'    [{c_opcode(op)}] "{op}{operands}",\n')
    output.write("};\n#endif\n")
    entries, images, bodies = [], [], {}
    for number, (path, (pool, functions), retain, replace) in enumerate(image_pairs(paths, grid)):
        try:
            regions = list(lower(pool, functions, number))
        except (IndexError, KeyError, ValueError) as error:
            raise ValueError(f"{path}: invalid operands; use nervous -b to verify the module") from error
        print(f"{path}: {len(regions)} native loop(s)", file=sys.stderr)
        if not regions and not retain:
            continue
        chosen = {}
        for source, desc in regions:
            output.write(source + "\n")
            sym = desc["symbol"]
            arity, stack, depth = (desc[k] for k in ("arity", "stack", "depth"))
            chosen[desc["function_index"]] = (len(entries), desc["entry"])
            entries.append(f"{{{arity}, {stack}, {depth}, {sym}}}")
        pool_name, funcs_name = f"pool_{number}", f"functions_{number}"
        output.write(array(f"static DerivedConst {pool_name}", [c_constant(k) for k in pool]))
        rows = []
        for f in functions:
            if f.code not in bodies:
                body_name = f"body_{len(bodies)}"
                bodies[f.code] = body_name
                instructions = []
                for op, args in f.code:
                    enum = c_opcode(op)
                    operands = args + (0,) * (4 - len(args))
                    instructions.append("{" + ", ".join([enum, *map(str, operands)]) + "}")
                output.write(array(f"static NvInsn {body_name}", instructions))
            index, entry = chosen.get(f.index, (-1, 0))
            rows.append(f'{{"{f.name}", {f.nreg}, {len(f.code)}, {index}, {entry}, {bodies[f.code]}}}')
        output.write(array(f"static DerivedFunc {funcs_name}", rows))
        images.append(f"{{{len(pool)}, {len(functions)}, {pool_name}, {funcs_name}, {len(images)+2 if replace else 0}}}")
    output.write(array("DerivedEntry nvnativeentries", entries))
    output.write(array("DerivedImage nvnativeimages", images))
    output.write(f"int nvnnativeimages = {len(images)};\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-o", "--output", required=True, type=Path)
    parser.add_argument("--grid", action="store_true", help="consider compiler-generated .grid companions")
    parser.add_argument("modules", nargs="+", type=Path)
    opt = parser.parse_args()
    if any(p.resolve() == opt.output.resolve() for p in opt.modules):
        parser.error("output would replace an input module")
    temp = None
    try:
        with NamedTemporaryFile(mode="w", dir=opt.output.parent, encoding="ascii", delete=False) as f:
            temp = Path(f.name)
            generate(opt.modules, f, opt.grid)
        temp.replace(opt.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    finally:
        if temp is not None and temp.exists():
            temp.unlink()


if __name__ == "__main__":
    main()
