"""Print the native loop roots to protect during the grid compiler pass."""
import sys
from pathlib import Path
from generate import lower, read_image

pool, functions = read_image(Path(sys.argv[1]))
indices = [str(desc["function_index"]) for _, desc in lower(pool, functions, 0)]
print("," + ",".join(indices) + ",")
