#!/usr/bin/env python3
"""Make what brings panlink to Panos, with the program, its documents and an example: two floppies, and a zip.

    uv run --locked python tools/make-panos-discs.py PANLINK_RIF OUTPUT_DIRPATH

panlink-VERSION-panos.ssd is a DFS floppy of 200 KB, for any machine, and panlink-VERSION-panos.adl an ADFS one of 640 KB,
for a 32016 fast enough for an ADFS that reads floppies. Both have an installer. panlink-VERSION-panos.zip has the files as
they are when installed, with their RISC OS types, to unpack on an Econet file server.

Panos keeps a file NAME-TYPE on a DFS floppy as NAME, of up to seven characters, in a directory whose one letter is
the type's: panlink-rif is R.panlink. A type that has no letter, such as -s, stays in the name, which with it can have only
seven characters: hello-s is $.hello-s. On ADFS and file servers, NAME-TYPE is NAME in the directory _TYPE.
"""
import datetime
import functools
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from oaknut.adfs import ADFS, ADFS_L
from oaknut.dfs import ACORN_DFS_80T_SINGLE_SIDED, DFS
from oaknut.disc.mount import resolve_mount
from oaknut.file import AcornMeta
from oaknut.filesystem import create_filesystem, creating_filesystem
from oaknut.filesystem.host import import_host_file

ROOT_DIRPATH = Path(__file__).resolve().parents[1]
VERSION = re.search(r'^#define PANLINK_VERSION "(.+)"', (ROOT_DIRPATH / "core/pl.h").read_text(), re.MULTILINE)[1]
DFS_LETTERS = {"rif": "r", "cmd": "e", "txt": "t", "aof": "o"}
# In the zip, files are as Panos makes them on a server: of type Text, read and write for the owner, and read for others.
# The date is of 1986, as Panos 1.40 shows none after 1999.
ZIP_FILETYPE = 0xFFF
ZIP_ACCESS = 0x13
ZIP_DATESTAMP = datetime.datetime(1986, 12, 20, 12, 0)

DFS_INSTALL = """\
TO INSTALL IT on a hard disc, with this floppy in drive 0:

   dfs::0.install

or in drive 1:

   dfs::1.install -from dfs::1

That puts the program in $.PanosLib, so that you can type panlink in any
directory, and the example in $.panlink, which becomes the current one.
Without a hard disc, type dfs::0.panlink instead of panlink.
"""
ADFS_INSTALL = """\
TO INSTALL IT on a hard disc, with this floppy in drive 0, which is 4 to
ADFS:

   adfs::4.$.install

or in drive 1:

   adfs::5.$.install -from adfs::5.$

That puts the program in $.PanosLib, so that you can type panlink in any
directory, and the example in $.panlink, which becomes the current one.
"""
ZIP_INSTALL = """\
TO INSTALL IT on a file server, unpack the zip in the directory that has
PanosLib, with an archiver that keeps the files' types, such as SparkFS.
Its PanosLib has only panlink, and must join the one that is there, not
replace it. Then you can type panlink in any directory. The directory
panlink has this file and the example: make it the current one.
"""
EXAMPLE_CONTENTS = """\
  hello-aof    the example: an object, for you to link
  hello-s      its source, for the assembler panasm
  readme-txt   this file
  licence-txt  the licences
"""
DISC_CONTENTS = """\
ON THIS DISC
  panlink-rif  the program
  install-cmd  copies it all
""" + EXAMPLE_CONTENTS


def filled(filename: str, **values: str) -> bytes:
    """A document from panos/, with each @NAME@ line or word replaced."""
    text = (ROOT_DIRPATH / "panos" / filename).read_text("ascii")
    for name, value in values.items():
        text = text.replace(f"@{name}@\n" if value.endswith("\n") else f"@{name}@", value)
    return text.encode("ascii")


@functools.cache
def example() -> dict[str, bytes]:
    with tempfile.TemporaryDirectory() as temporary_dirname:
        aof_filepath = Path(temporary_dirname) / "hello.aof"
        subprocess.run(["panasm", "asm", ROOT_DIRPATH / "examples/hello.s", "--format", "aof", "-o", aof_filepath], check=True)
        return {"hello-s": (ROOT_DIRPATH / "examples/hello.s").read_bytes(), "hello-aof": aof_filepath.read_bytes()}


def documents(install: str, contents: str, pcc_licence: str) -> dict[str, bytes]:
    """The documents and the example, by their names on Panos."""
    return {
        "readme-txt": filled("readme.txt", VERSION=VERSION, INSTALL=install, CONTENTS=contents),
        "licence-txt": filled("licence.txt", PANLINK=(ROOT_DIRPATH / "LICENSE").read_text(), PCC=pcc_licence),
        **example(),
    }


def typed_path(name: str) -> list[str]:
    """Where Panos keeps DIRECTORY/NAME-TYPE on ADFS and file servers."""
    *dirnames, leaf = name.split("/")
    stem, kind = leaf.rsplit("-", 1)
    return [*dirnames, f"_{kind}", stem]


def write_dfs(output_filepath: Path, program: bytes, pcc_licence: str) -> None:
    files = {"panlink-rif": program, "install-cmd": filled("install.cmd", FROM1="dfs::1", FROM="dfs::0"),
             **documents(DFS_INSTALL, DISC_CONTENTS, pcc_licence)}
    with DFS.create_file(output_filepath, ACORN_DFS_80T_SINGLE_SIDED, title="PANLINK") as disc:
        for name, data in files.items():
            stem, kind = name.rsplit("-", 1)
            directory, leaf = (DFS_LETTERS[kind], stem) if kind in DFS_LETTERS else ("$", name)
            (disc.root / directory / leaf).write_bytes(data)
        print(f"{output_filepath.name}: {len(files)} files, {disc.free_sectors * 256} bytes free")


def write_adfs(output_filepath: Path, program: bytes, pcc_licence: str) -> None:
    files = {"panlink-rif": program, "install-cmd": filled("install.cmd", FROM1="adfs::5.$", FROM="adfs::4.$"),
             **documents(ADFS_INSTALL, DISC_CONTENTS, pcc_licence)}
    with ADFS.create_file(output_filepath, ADFS_L, title=f"panlink {VERSION}") as disc:
        for name, data in files.items():
            dirname, leaf = typed_path(name)
            if not (disc.root / dirname).exists():
                (disc.root / dirname).mkdir()
            (disc.root / dirname / leaf).write_bytes(data)
        print(f"{output_filepath.name}: {len(files)} files, {disc.free_space} bytes free")


def write_zip(output_filepath: Path, program: bytes, pcc_licence: str) -> None:
    files = {"PanosLib/panlink-rif": program,
             **{f"panlink/{name}": data
                for name, data in documents(ZIP_INSTALL, "THE FILES\n" + EXAMPLE_CONTENTS, pcc_licence).items()}}
    filesystem = create_filesystem(creating_filesystem(".zip"))
    filesystem.create(output_filepath, filesystem.default_geometry(".zip"), title="")
    with resolve_mount(f"{output_filepath}:", writable=True) as resolved:
        mount = resolved.mount
        made = set()
        for name, data in files.items():
            *dirnames, leaf = typed_path(name)
            directory = mount.default_directory()
            for dirname in dirnames:
                directory = mount.join(directory, dirname)
                if directory not in made:
                    mount.make_directory(directory, datestamp=ZIP_DATESTAMP)
                    made.add(directory)
            import_host_file(mount, mount.join(directory, leaf), data, AcornMeta(access=ZIP_ACCESS),
                             filetype=ZIP_FILETYPE, datestamp=ZIP_DATESTAMP)
    print(f"{output_filepath.name}: {len(files)} files, {output_filepath.stat().st_size} bytes")


def main(program_filepath: Path, output_dirpath: Path) -> None:
    program = program_filepath.read_bytes()
    pcc_licence = (ROOT_DIRPATH / "panos/pcc-licence.txt").read_text("ascii")
    output_dirpath.mkdir(parents=True, exist_ok=True)
    for kind, write in (("ssd", write_dfs), ("adl", write_adfs), ("zip", write_zip)):
        output_filepath = output_dirpath / f"panlink-{VERSION}-panos.{kind}"
        output_filepath.unlink(missing_ok=True)
        write(output_filepath, program, pcc_licence)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*map(Path, sys.argv[1:]))
