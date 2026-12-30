#!/usr/bin/env python3
"""Put panlink in an archive for one kind of computer, with its licence, a readme and the example.

    package-program.py PROGRAM PLATFORM OUTPUT_DIRPATH

makes OUTPUT_DIRPATH/panlink-VERSION-PLATFORM.tar.gz, or .zip for Windows.
"""
import re
import shutil
import sys
import tempfile
from pathlib import Path

ROOT_DIRPATH = Path(__file__).resolve().parents[1]
README = """panlink {version}: a linker for Acorn Panos

It links Acorn object files (-aof) and libraries (-lib) to a program for Panos (-rif), on Acorn's 32016 Second Processor
for the BBC Micro. This one program is all there is to install: put it in a directory on your PATH.

    panlink -o hello.rif hello.aof -l pcc.lib -l C.lib -l Pas.lib -l Panos.lib

panlink -h lists the options. pcc.lib comes with PCC for Panos, whose command panos-pcc --link has panlink in it already.
The other libraries are Acorn's: copy them from the directory PanosLib of your Panos disc. The example needs only the last:

    panasm -aof -o hello.aof examples/hello.s
    panlink hello.aof -l Panos.lib

There is a version that runs on Panos too. For that, and to report faults: https://github.com/rob-smallshire/panlink
{note}"""
MACOS_NOTE = """
macOS may refuse to open a downloaded program that is not signed, as this one is not. If so, run:

    xattr -d com.apple.quarantine panlink
"""


def main(program_filepath: Path, platform: str, output_dirpath: Path) -> None:
    version = re.search(r'^#define PANLINK_VERSION "(.+)"', (ROOT_DIRPATH / "core/pl.h").read_text(), re.MULTILINE)[1]
    name = f"panlink-{version}-{platform}"
    windows = platform.startswith("windows")
    with tempfile.TemporaryDirectory() as temporary_dirname:
        dirpath = Path(temporary_dirname) / name
        shutil.copytree(ROOT_DIRPATH / "examples", dirpath / "examples")
        shutil.copy(ROOT_DIRPATH / "LICENSE", dirpath / "LICENSE.txt")
        (dirpath / "README.txt").write_text(README.format(
            version=version, note=MACOS_NOTE if platform.startswith("macos") else ""))
        installed_filepath = dirpath / ("panlink.exe" if windows else "panlink")
        shutil.copy(program_filepath, installed_filepath)
        installed_filepath.chmod(0o755)
        output_dirpath.mkdir(parents=True, exist_ok=True)
        print(shutil.make_archive(str(output_dirpath / name), "zip" if windows else "gztar", temporary_dirname, name))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]).resolve())
