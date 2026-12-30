"""Copy Acorn's libraries, and the hard disc with Panos, out of Beebium's preset. They are Acorn's: don't publish them.

    uv run --locked python tools/acorn-libraries.py OUTPUT_DIRPATH

OUTPUT_DIRPATH then has C.lib, Pas.lib, Panos.lib, panos.dat and panos.dsc.
"""
import sys
import zipfile
from pathlib import Path

import beebium.server
from oaknut.adfs import ADFS

output_dirpath = Path(sys.argv[1])
output_dirpath.mkdir(parents=True, exist_ok=True)
preset_filepath = Path(beebium.server.preset_dirpath()) / "model-b-plus-32016-copro.beebium-preset"
with zipfile.ZipFile(preset_filepath) as preset:
    for name in preset.namelist():
        if Path(name).suffix in (".dat", ".dsc"):
            (output_dirpath / f"panos{Path(name).suffix}").write_bytes(preset.read(name))
with ADFS.from_file(output_dirpath / "panos.dat", read_only=True) as disc:
    for name in ("C", "Pas", "Panos"):
        # Panos keeps C-lib in PanosLib as C in the directory _lib there
        (output_dirpath / f"{name}.lib").write_bytes((disc.root / "PanosLib" / "_lib" / name).read_bytes())
