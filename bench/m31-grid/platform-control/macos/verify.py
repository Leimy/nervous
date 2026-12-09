from pathlib import Path
import sys
def manifest(path):
    return {Path(name).name:digest for digest,name in (line.split(maxsplit=1) for line in Path(path).read_text().splitlines())}
reference=manifest('native.sha256')
measured=manifest(Path(sys.argv[1])/'build.sha256')
assert reference==measured, 'The BEAM executable, a benchmark module or the prepared grid differs from the native run'
print('Matched the BEAM executable, benchmark modules and prepared grid.')
