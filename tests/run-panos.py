#!/usr/bin/env python3
"""Use one of panlink's packages for Panos as its readme-txt says, on an emulated BBC Micro with a 32016 and Panos 1.40.

    uv run --locked python tests/run-panos.py PACKAGE

PACKAGE is the DFS floppy (.ssd), the ADFS one (.adl) or the zip for a file server. The ADFS floppy is tried with the 32016
of 10 MHz, as the ADFS for 6 MHz can't read floppies. The zip's files go on the hard disc, in place of a file server.

It installs panlink from the package, and links and runs the example. Then it links the programs of tests/data, and panlink
itself from the objects in build/panos, for which tools/build-panos.sh must have run. All must be the same as on this computer,
and as what Acorn's linker makes there.
"""
import os
import shutil
import sys
import zipfile
from pathlib import Path

ROOT_DIRPATH = Path(__file__).resolve().parents[1]
DATA_DIRPATH = ROOT_DIRPATH / "tests/data"
PANOS_DIRPATH = ROOT_DIRPATH / "build/panos"
PRESET = "model-b-plus-32016-copro"
FAST_PRESET = "model-b-plus-large-32016-copro"
ZIP_FILETYPE = 0xFFF


def panos_path(disc, name):
    """The path of DIRECTORY.NAME-TYPE, which Panos keeps on ADFS as NAME in the directory _TYPE"""
    *dirnames, leaf = name.split(".")
    stem, _, kind = leaf.rpartition("-")
    path = disc.root
    for dirname in [*dirnames, f"_{kind}"]:
        path = path / dirname
    return path / stem


def put(disc, name, data):
    path = panos_path(disc, name)
    missing = []
    while not path.parent.exists():
        path = path.parent
        missing.append(path)
    for directory in reversed(missing):
        directory.mkdir()
    panos_path(disc, name).write_bytes(data)


def unpack_on_hard_disc(archive_filepath, disc):
    """Unpack the zip as a file server's archiver would, and check that every file has its RISC OS type."""
    with zipfile.ZipFile(archive_filepath) as archive:
        for info in archive.infolist():
            path = disc.root
            for part in info.filename.rstrip("/").split("/"):
                if path != disc.root and not path.exists():
                    path.mkdir()
                path = path / part
            if info.is_dir():
                continue
            # The extra field of SparkFS: "AC", its size, "ARC0", then the load address, FFFtttdd for type ttt
            at = info.extra.find(b"ARC0")
            load = int.from_bytes(info.extra[at + 4:at + 8], "little")
            if at < 0 or load >> 8 != 0xFFF000 | ZIP_FILETYPE:
                sys.exit(f"{info.filename}: has no RISC OS type, or not {ZIP_FILETYPE:03X}")
            path.write_bytes(archive.read(info))


def main(package_filepath):
    kind = package_filepath.suffix
    work_dirpath = ROOT_DIRPATH / "build" / f"test-{kind[1:]}"
    shutil.rmtree(work_dirpath, ignore_errors=True)
    work_dirpath.mkdir(parents=True)
    os.environ["BEEBIUM_CONSOLE_DIRPATH"] = str(work_dirpath)
    from beebium.console.session import Console
    from oaknut.adfs import ADFS

    # Copies, as the machine may write to the hard disc and to the floppy
    for suffix in ("dat", "dsc"):
        shutil.copy(ROOT_DIRPATH / f"build/acorn/panos.{suffix}", work_dirpath / f"disc.{suffix}")
    hard_disc_filepath = work_dirpath / "disc.dat"
    objects = sorted(PANOS_DIRPATH.glob("*.aof"))
    with ADFS.from_file(hard_disc_filepath) as disc:
        for filepath in sorted(DATA_DIRPATH.glob("*.aof")) + objects:
            put(disc, f"t.{filepath.stem.replace('-', '')}-aof", filepath.read_bytes())
        put(disc, "PanosLib.pcc-lib", (PANOS_DIRPATH / "pcc.lib").read_bytes())
        put(disc, "t.list-lnk", b"biga,\nbigb\n")
        if kind == ".zip":
            unpack_on_hard_disc(package_filepath, disc)
    server_args = ["--speed", "50", "--scsi-hdd", f"id=disc:image={hard_disc_filepath}"]
    if kind != ".zip":
        server_args += ["--floppy", f"0:{shutil.copy(package_filepath, work_dirpath / f'floppy{kind}')}"]
    console = Console.launch(f"panlink-{kind[1:]}", preset=FAST_PRESET if kind == ".adl" else PRESET, server_args=server_args)

    def panos(line, *expected, result=0, timeout=300):
        answer = console.run(line, prompt="->", timeout=timeout)
        text = answer.text.replace("\r", "")
        print(text, end="", flush=True)
        if not answer.at_prompt:
            sys.exit(f"\n{line}: no prompt after {timeout} emulated seconds")
        for wanted in expected:
            if wanted not in text:
                sys.exit(f"\n{line}: did not print {wanted!r}")
        if line != "*Panos":
            code = console.run("show var cli$resultcode", prompt="->", timeout=60).text
            if ('"16_0"' in code) == bool(result):
                sys.exit(f"\n{line}: the result was {code}")

    try:
        panos("*Panos")
        if kind == ".zip":
            panos("set dir adfs::0.$.panlink")
        root = {".ssd": "dfs::0.", ".adl": "adfs::4.$.", ".zip": ""}[kind]
        panos(f"copy {root}readme-txt", "TO INSTALL IT", "https://github.com/rob-smallshire/panlink")
        if kind != ".zip":
            panos(f"{root}install", "panlink is installed")
        panos("panlink hello")
        panos("hello", "Hello from a program linked by panlink")
        panos("panlink -help", "wild-cards")
        panos("panlink -identify", "panlink ")

        panos("set dir adfs::0.$.t")
        panos("panlink areas* -image areas")
        panos("panlink -via list -image big-rif")
        panos("panlink C_INIT,pl* pcc,c,pas -image self -map")
        panos("link C_INIT,pl* PanosLib:pcc,c,pas -image acorn", timeout=600)

        panos("panlink", "no object files", result=1)
        panos("panlink nothing", "can't open nothing-aof", result=1)
        panos("panlink q* pas", "no file matches q*-aof", result=1)
        panos("panlink areasa nolib", "there is no library nolib-lib", result=1)
        panos("panlink areasa -nosuch", "'-nosuch' not known", result=1)
        panos("panlink areasa -image wrong", "other is not defined", "so there is no wrong-rif", result=1)
        panos("panlink list-lnk", "isn't an Acorn object file", result=1)
    finally:
        console.stop()

    with ADFS.from_file(hard_disc_filepath, read_only=True) as disc:
        if panos_path(disc, "t.wrong-rif").exists():
            sys.exit("wrong-rif was made")
        if b"C_STARTUP" not in panos_path(disc, "t.self-map").read_bytes():
            sys.exit("self-map isn't a map of the program")
        for name, expected_filepath in (("areas-rif", DATA_DIRPATH / "areas.rif"), ("big-rif", DATA_DIRPATH / "big.rif"),
                                        ("self-rif", PANOS_DIRPATH / "panlink.rif"), ("acorn-rif", PANOS_DIRPATH / "panlink.rif")):
            made = panos_path(disc, f"t.{name}").read_bytes()
            if made != expected_filepath.read_bytes():
                (work_dirpath / name).write_bytes(made)
                sys.exit(f"{name}: not the same as {expected_filepath}")
            print(f"{name}: the same {len(made)} bytes")
    hard_disc_filepath.unlink()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(Path(sys.argv[1]).resolve())
