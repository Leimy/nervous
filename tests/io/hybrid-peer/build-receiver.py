"""Build the experimental Plan 9/amd64 SSH receiver with Go 1.26.4."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

# Go sends each runtime worker "go: exit " followed by a NUL-terminated
# status. Match byte by byte so a shorter, unrelated note falls through.
# In the matching case replace sigtramp's first stack argument with the
# status pointer and tail-call the existing Plan 9 exits syscall stub.
trampoline = """
DATA nervousExitNote<>+0(SB)/8, $"go: exit"
DATA nervousExitNote<>+8(SB)/1, $32
GLOBL nervousExitNote<>(SB), RODATA|NOPTR, $9

TEXT runtime·sigtramp(SB),NOSPLIT|NOFRAME,$0
    MOVQ note+8(FP), AX
    TESTQ AX, AX
    JE ordinarynote
    LEAQ nervousExitNote<>(SB), CX
    XORL DX, DX
matchnote:
    MOVB (CX)(DX*1), BX
    CMPB (AX)(DX*1), BX
    JNE ordinarynote
    INCQ DX
    CMPQ DX, $9
    JNE matchnote
    ADDQ DX, AX
    MOVQ AX, ureg+0(FP)
    JMP runtime·exits(SB)
ordinarynote:
"""


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: python3 build-receiver.py output-file")
    output = Path(sys.argv[1]).resolve()
    work = Path(__file__).resolve().parent
    env = dict(os.environ, GOOS="plan9", GOARCH="amd64", CGO_ENABLED="0")
    config = json.loads(subprocess.check_output(
        ["go", "env", "-json", "GOROOT", "GOVERSION"], cwd=work, env=env))
    if config["GOVERSION"] != "go1.26.4":
        sys.exit("review the Plan 9 exit-note overlay before changing Go versions")
    source = Path(config["GOROOT"]) / "src/runtime/sys_plan9_amd64.s"
    marker = "TEXT runtime·sigtramp(SB),NOSPLIT|NOFRAME,$0\n"
    original = source.read_text()
    if original.count(marker) != 1:
        sys.exit("unexpected Plan 9 note trampoline")
    with tempfile.TemporaryDirectory() as directory:
        patched = Path(directory) / source.name
        patched.write_text(original.replace(marker, trampoline))
        overlay = Path(directory) / "overlay.json"
        overlay.write_text(json.dumps({"Replace": {str(source): str(patched)}}))
        subprocess.run(["go", "build", "-overlay", str(overlay), "-trimpath",
                        "-ldflags=-s -w", "-o", str(output), "."],
                       env=env, cwd=work, check=True)


if __name__ == "__main__":
    main()
