"""The legacy sample blob is absent in the unified engine."""
import sys
from pathlib import Path
Path(sys.argv[1]).write_text("static const uint8_t SMP_DATA[1] = {0\n};\n")
