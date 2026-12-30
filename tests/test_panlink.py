"""Tests of panlink, on small objects that are made here and on two programs that Acorn's linker has linked too.

Programs with Acorn's own libraries are tested if there is a directory "acorn" beside this one, which git ignores, as they
can't be in this repository. Its "libraries" has C.lib, Pas.lib, Panos.lib and f77.lib from a Panos disc, and "cases" has
a directory for each program: *.aof, *.lib, out.rif from Acorn's linker, and in "libraries" the names of those of Acorn's
that it needs, if they aren't C Pas Panos.

The variable PANLINK_PROGRAM can name another build to test.
"""
import os
import random
import struct
import subprocess
from pathlib import Path

import pytest

TESTS_DIRPATH = Path(__file__).parent
ACORN_DIRPATH = TESTS_DIRPATH.parent / "acorn"
PROGRAM_FILEPATH = Path(os.environ.get("PANLINK_PROGRAM", TESTS_DIRPATH.parent / "build" / "panlink-debug")).resolve()
READONLY, PIC, SHARED, CODE, COMMON, NOINIT = 1, 2, 4, 8, 16, 64
CODE_FLAGS = READONLY | PIC | SHARED | CODE
CASE, DEFERRED = 2, 32


def number(n):
    return b"\xe0" + struct.pack("<I", n & 0xFFFFFFFF)


def name(s):
    return bytes([len(s)]) + s.encode("latin1")


def area(flags, size, align=2, common=""):
    return b"\x04" + struct.pack("<IB", flags, align) + number(size) + name(common)


def position(tag, at=0):
    return b"\x06" + number(tag) + number(at)


def store(data):
    return b"\x07" + number(len(data)) + data


def procedure(symbol, offset=0):
    return b"\x05\x02" + number(offset) + name(symbol)


def link(n, symbol, module=""):
    return b"\x09" + number(n) + b"\x04" + name(module) + name(symbol)


def module(title, *commands, flags=CASE):
    return b"\x01PbE2" + bytes([flags]) + name(title) + name("a time") + name("a test") + b"".join(commands) + b"\x02"


def code(title, *commands, size=4, **options):
    """A module whose code is its title, repeated"""
    return module(title, area(CODE_FLAGS, size), position(1), store((title.encode() * size)[:size]), *commands, **options)


ENTRY = b"\x10" + number(0)
PANOS = module("IO", procedure("WriteByte"), flags=DEFERRED)


class Result:
    def __init__(self, run, filepath):
        self.status, self.messages, self.output = run.returncode, run.stderr, run.stdout
        self.image = filepath.read_bytes() if filepath.exists() else None

    def words(self, at, count):
        return struct.unpack_from(f"<{count}I", self.image, at)

    def links(self):
        """The kind and value of each word of the link tables, of a program with nothing else that is read-only"""
        modules, count = self.words(8, 2)
        kinds = self.image[128 + (modules + 1) // 2 * 4:]
        end = len(self.image) - (self.words(56, 1)[0] + 15 & ~15)
        start = end - (4 * count + 15 & ~15)
        return [(kinds[i // 2] >> i % 2 * 4 & 15, value) for i, value in enumerate(self.words(start, count))]


@pytest.fixture
def panlink(tmp_path):
    def run(objects, libraries=(), extra=()):
        arguments = [str(PROGRAM_FILEPATH), "-o", str(tmp_path / "out.rif"), *extra]
        for i, data in enumerate(objects):
            (tmp_path / f"o{i}.aof").write_bytes(data)
            arguments.append(str(tmp_path / f"o{i}.aof"))
        for i, data in enumerate(libraries):
            (tmp_path / f"l{i}.lib").write_bytes(data)
            arguments += ["-l", str(tmp_path / f"l{i}.lib")]
        environment = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}
        (tmp_path / "out.rif").unlink(missing_ok=True)
        result = Result(subprocess.run(arguments, capture_output=True, text=True, timeout=30, env=environment),
                        tmp_path / "out.rif")
        assert "Sanitizer" not in result.messages and "runtime error" not in result.messages, result.messages
        assert result.status in (0, 1)
        assert (result.image is None) == (result.status == 1)
        return result
    return run


# ---- The same as Acorn's linker ----

@pytest.mark.parametrize("program", ["big", "areas"])
def test_same_as_acorns_linker(panlink, program):
    """big has a module with more than 64 KB of code, and areas has one of every kind"""
    data_dirpath = TESTS_DIRPATH / "data"
    result = panlink([(data_dirpath / f"{program}-{m}.aof").read_bytes() for m in "ab"], [PANOS])
    assert result.messages == ""
    assert result.image == (data_dirpath / f"{program}.rif").read_bytes()


def cases():
    return sorted(path.parent for path in (ACORN_DIRPATH / "cases").glob("*/out.rif"))


@pytest.mark.parametrize("case_dirpath", cases(), ids=lambda path: path.name)
def test_acorns_libraries(panlink, case_dirpath):
    order_filepath = case_dirpath / "libraries"
    order = order_filepath.read_text().split() if order_filepath.exists() else ["C", "Pas", "Panos"]
    result = panlink([path.read_bytes() for path in sorted(case_dirpath.glob("*.aof"))],
                     [path.read_bytes() for path in sorted(case_dirpath.glob("*.lib"))] +
                     [(ACORN_DIRPATH / "libraries" / f"{library}.lib").read_bytes() for library in order])
    assert result.image == (case_dirpath / "out.rif").read_bytes()


# ---- Which modules ----

def test_only_what_is_needed(panlink):
    library = code("unused", procedure("x")) + code("used", procedure("y"), link(0, "z")) + code("too", procedure("z"))
    result = panlink([code("main", ENTRY, link(0, "y"))], [library])
    assert result.words(8, 1) == (3,)
    assert b"used" in result.image and b"too" in result.image and b"unus" not in result.image


def test_undefined(panlink):
    result = panlink([code("main", ENTRY, link(0, "nothing"))])
    assert "nothing is not defined, for main in" in result.messages


def test_no_entry(panlink):
    assert "where the program starts" in panlink([code("main")]).messages


def test_unused_object(panlink):
    result = panlink([code("main", ENTRY), code("other")])
    assert result.status == 0 and "nothing in" in result.messages


def test_capitals(panlink):
    """They matter if either module says so, even once another has asked for the name: see issue 32 of acorn-32016-notes"""
    small, capital = code("small", procedure("name")), code("capital", procedure("Name"))
    both = panlink([code("main", ENTRY, link(0, "name"), link(1, "Name")), small, capital])
    assert [value for _, value in both.links()[4:6]] == [2, 3]
    assert panlink([code("main", ENTRY, link(0, "NAME")), small]).status == 1
    old = code("small", procedure("name"), flags=0)
    assert panlink([code("main", ENTRY, link(0, "NAME"), flags=0), old]).status == 0
    main = code("main", ENTRY, link(0, "Allocate"), link(1, "old"))
    deferred = module("Store", procedure("Allocate"), flags=DEFERRED)
    result = panlink([main, code("old", procedure("old"), link(0, "ALLOCATE"), flags=0)], [deferred])
    assert result.status == 0
    assert [kind for kind, _ in result.links()].count(6) == 2


# ---- Names that are defined twice ----

def test_twice_in_objects(panlink):
    objects = [code("main", ENTRY, link(0, "x")), code("a", procedure("x"), procedure("a")), code("b", procedure("x"), procedure("b"))]
    assert panlink(objects).status == 0
    objects[0] = code("main", ENTRY, link(0, "x"), link(1, "b"))
    assert "x is defined twice: by a in" in panlink(objects).messages


def test_own_definition_first(panlink):
    objects = [code("main", ENTRY, link(0, "x"), link(1, "b"), procedure("x")), code("b", procedure("x"), procedure("b"), link(0, "x"))]
    result = panlink(objects)
    assert result.messages == ""
    assert [value for _, value in result.links() if value] == [1, 2, 2]


@pytest.mark.parametrize("wanted_first", ["x", "y"])
def test_program_before_library(panlink, wanted_first):
    other = "y" if wanted_first == "x" else "x"
    main = code("main", ENTRY, link(0, wanted_first), link(1, other))
    result = panlink([main, code("mine", procedure("x"))], [code("theirs", procedure("x"), procedure("y"))])
    assert result.status == 0 and "x is that of mine in" in result.messages
    assert sorted(value for _, value in result.links() if value) == [2, 3]


def test_names_like_panoss(panlink):
    """A program's stop isn't Panos's Stop, even if its compiler doesn't care about capitals. STOP could be either."""
    main = code("main", ENTRY, link(0, "stop"), link(1, "library"), flags=0)
    stop, panos = code("mine", procedure("stop"), flags=0), module("Program", procedure("Stop"), flags=DEFERRED)
    result = panlink([main, stop], [code("c", procedure("library"), link(0, "Stop"), flags=0), panos])
    assert result.messages == ""
    assert [(kind, value) for kind, value in result.links() if value][:2] == [(1, 2), (1, 3)]
    assert [kind for kind, _ in result.links()].count(6) == 1
    result = panlink([main, stop], [code("c", procedure("library"), link(0, "Stop"), link(1, "STOP"), flags=0), panos])
    assert "STOP is defined twice" in result.messages


def test_module_named(panlink):
    objects = [code("main", ENTRY, link(0, "open", "a"), link(1, "open", "b")), code("a", procedure("open")), code("b", procedure("open"))]
    result = panlink(objects)
    assert result.messages == "" and [value for _, value in result.links() if value] == [2, 3]


# ---- Faults in objects ----

@pytest.mark.parametrize("data, message", [
    (b"", "is empty"),
    (b"hello", "isn't an Acorn object file"),
    (code("main", ENTRY)[:-1], "cut short"),
    (code("main", ENTRY, b"\x63"), "a command is unknown"),
    (code("main", ENTRY, store(b"12345678")), "more in an area than its size"),
    (code("main", ENTRY, position(9)), "no such area"),
    (code("main", ENTRY, area(0, 0x7FFFFFFF)), "larger than the 32016's memory"),
    (code("main", ENTRY, link(-1, "main")), "reserved link"),
    (code("main", ENTRY, link(0x7FFFFFFF, "main"), procedure("main")), "too large"),
    (code("main", ENTRY, position(1), b"\x0b\x01" + number(0) + number(1)), "an address is in an area that may not"),
    (code("main", ENTRY, link(0, "x"), procedure("x", 999)), "outside its code"),
])
def test_faults(panlink, data, message):
    result = panlink([data])
    assert result.status == 1 and message in result.messages


def test_damaged_objects(panlink):
    """Whatever is wrong with a file, panlink says so or links it: the fixture sees that it doesn't fail otherwise"""
    chance = random.Random(32016)
    good = (TESTS_DIRPATH / "data" / "areas-a.aof").read_bytes()
    other = (TESTS_DIRPATH / "data" / "areas-b.aof").read_bytes()
    for _ in range(150):
        data = bytearray(good)
        for _ in range(chance.choice((1, 1, 3))):
            at = chance.randrange(len(data))
            if chance.random() < 0.7:
                data[at] = chance.randrange(256)
            else:
                del data[at:at + chance.randrange(1, 9)]
        panlink([bytes(data), other], [PANOS])


def test_map(panlink, tmp_path):
    panlink([code("main", ENTRY, procedure("start"))], extra=["-m", str(tmp_path / "map")])
    text = (tmp_path / "map").read_text()
    assert "main, in" in text and "start" in text
