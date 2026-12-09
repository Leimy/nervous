"""Time old/new Nervous modules and the unchanged Erlang search in alternating order."""
import os
from pathlib import Path
import re
import subprocess
import sys

guest, native, output = sys.argv[1:]
if not re.fullmatch(r"/[A-Za-z0-9_./-]+", guest):
    raise SystemExit("expected an absolute rc path with simple characters")
out = Path(output)
bridge = os.environ.get("VZRUN", "/Users/dave/srcs/9vz/vzrun/vzrun")
with (out/"limb.trials").open("x") as limb, (out/"otp.trials").open("x") as otp:
    for block in range(1, 13):
        for side in (("limb","otp") if block % 2 else ("otp","limb")):
            if side == "limb":
                rc = f"cd {guest} && rc block.rc {block}"
                if block == 1:
                    rc = f"cd {guest} && rc block.rc 0 && rc block.rc {block}"
                text = subprocess.check_output([bridge,"-t","60",rc], text=True)
                limb.write(text)
                limb.flush()
            else:
                text = subprocess.check_output(["erl","+S","1:1","-noshell","-eval",
                    f"native_runner:block({block}),halt()."], cwd=native, text=True, timeout=60)
                otp.write(text)
                otp.flush()
