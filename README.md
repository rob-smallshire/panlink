# panlink

A linker for Acorn Panos, the operating system of Acorn's 32016 second processor for the BBC Micro. It runs on a
modern computer, and links Acorn object files (`-aof`) and libraries (`-lib`) to a program that Panos can run (`-rif`).

It makes the same program as Acorn's own linker, V1.12, byte for byte, wherever Acorn's accepts the objects, in every
case that we have compared: programs in C, Pascal, FORTRAN and assembly language, PCC compiled by itself, and
MicroPython. It also links some programs that Acorn's refuses.

## Building

It needs a C compiler and make:

    make

This makes `build/panlink`.

## Use

    panlink -o hello.rif hello.aof -l pcc.lib -l C.lib -l Pas.lib -l Panos.lib

| Option | Meaning |
|---|---|
| `-o OUTPUT` | the name of the program. Otherwise it is that of the first object, with `.rif` |
| `-l LIBRARY` | take what is needed from this library. Libraries are searched in the order given, after the objects |
| `-m MAP` | write a map to this file: where every module, area and symbol is |

Acorn's libraries are not here, as they are Acorn's. Copy them from the directory `PanosLib` of your Panos disc. A C
program needs `C-lib`, `Pas-lib` and `Panos-lib`, and one compiled by
[PCC](https://github.com/rob-smallshire/panos-pcc-ns32k) needs PCC's library before them. Unlike Acorn's linker, panlink
never adds a library by itself.

## Differences from Acorn's linker

- **A program can replace a library's procedure.** If both have one of the same name, everything but the library's own
  module uses the program's, and there is a warning. Acorn's linker refuses such a program. Two definitions in the
  objects are an error if a third module uses the name without saying which.
- **Capital letters** matter if either module says that they do. With Acorn's linker, a name that one module looks for
  with regard to capitals may then not be found for another that asks without, such as `Allocate` and `ALLOCATE`.
  If neither does, a name with the same capitals comes first, so a program's `stop` and Panos's `Stop` can both be used.
- There is no option for large programs, like Acorn's `-biglink`. They are all linked the same way.
- It doesn't write other formats than `-rif`, and the map isn't in the format of Acorn's.
- Commands to check that modules agree (AOF command 10) are read, but not acted on. No object that we have seen uses them.

## The format of programs

[docs/acorn-relocatable-image-format.md](docs/acorn-relocatable-image-format.md) describes `-rif` files, enough to read, write and
link them. `tools/readrif.py` reads and checks one, and `tools/handmade.py` makes some from that description alone.

## Tests

    make test

This needs [uv](https://docs.astral.sh/uv/). It uses a build that checks memory and arithmetic, on small objects and on
two programs in `tests/data` that Acorn's linker has linked. `tests/test_panlink.py` says how to add programs that use
Acorn's libraries.

## Licence

MIT: see [LICENSE](LICENSE).
