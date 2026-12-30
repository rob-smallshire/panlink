# panlink

A linker for Acorn Panos, the operating system of Acorn's 32016 second processor for the BBC Micro. It links Acorn object files
(`-aof`) and libraries (`-lib`) to a program that Panos can run (`-rif`). It runs on Panos itself, and on Linux, macOS and Windows.

It makes the same program as Acorn's own linker, V1.12, byte for byte, wherever Acorn's accepts the objects, in every
case that we have compared: programs in C, Pascal, FORTRAN and assembly language, PCC compiled by itself, and
MicroPython. It also links some programs that Acorn's refuses.

## Getting it

The [latest release](https://github.com/rob-smallshire/panlink/releases/latest) has it for Panos, as a DFS floppy (`panos.ssd`), an ADFS
floppy (`panos.adl`) and a zip for an Econet file server (`panos.zip`), and for modern computers.

To build it for the computer that you are using, you need a C compiler and make:

    make

This makes `build/panlink`. [Building it for Panos](#building-it-for-panos) is below.

## Use on Panos

Put the DFS floppy in drive 0 and install it on the hard disc, with the example, which becomes the current directory. Then link that
and run it:

```
-> dfs::0.install
-> panlink hello
-> hello
Hello from a program linked by panlink
```

With the ADFS floppy, for a 32016 of 8 or 10 MHz, the first command is `adfs::4.$.install`. The zip needs no installer: unpack it in the
directory that has `PanosLib`, with an archiver that keeps RISC OS file types, such as SparkFS.

A program in C from [PCC](https://github.com/rob-smallshire/panos-pcc-ns32k) needs PCC's library and two of Acorn's:

```
-> panlink main,screen pcc,c,pas
```

This links `main-aof` and `screen-aof` to `main-rif`. Leave out `pcc` if Acorn's `cc` compiled them. Names of objects may have
wild-cards, such as `p*`.

| Option | Meaning |
|---|---|
| `-image NAME` | the name of the program. Otherwise it is that of the first object |
| `-map [NAME]` | write a map too, to `NAME-map`, or with the program's name |
| `-via NAME` | the file `NAME-lnk` has the names of more objects |
| `-help`, `-identify` | explain the command, print the version |

A library is looked for as you name it, then with the variable `Link$Lib` that Panos sets for Acorn's, then in `PanosLib`. Those in
`Link$Lib_List`, which is `Panos`, are always searched, after yours.

The commands are those of Acorn's `link`, without some of its options: `-force`, `-absolute`, `-base`, `-shortmap`, `-notranslib` and
`-noliblist`. `-biglink` is accepted and does nothing, as it isn't needed.

## Use on a modern computer

    panlink -o hello.rif hello.aof -l pcc.lib -l C.lib -l Pas.lib -l Panos.lib

| Option | Meaning |
|---|---|
| `-o OUTPUT` | the name of the program. Otherwise it is that of the first object, with `.rif` |
| `-l LIBRARY` | take what is needed from this library. Libraries are searched in the order given, after the objects |
| `-m MAP` | write a map to this file: where every module, area and symbol is |

Acorn's libraries are not here, as they are Acorn's. Copy them from the directory `PanosLib` of your Panos disc. A C
program needs `C-lib`, `Pas-lib` and `Panos-lib`, and one compiled by
[PCC](https://github.com/rob-smallshire/panos-pcc-ns32k) needs PCC's library before them. On a
modern computer, panlink never adds a library by itself.

## Compared with Acorn's linker

Both make the same programs, byte for byte, in every case below. These are the times in seconds to link them on a 6 MHz 32016 with 1 MB
and a hard disc, from typing the command to the next prompt:

| Program | Size | Acorn's `link` 1.12 | panlink | |
|---|---|---|---|---|
| a small program in Pascal | 24 KB | 13.7 | 13.3 | 3% less |
| a small program in FORTRAN | 13 KB | 17.7 | 15.2 | 14% less |
| a small program in C, with PCC's library | 36 KB | 22.9 | 21.5 | 6% less |
| PCC's preprocessor | 81 KB | 30.7 | 30.1 | 2% less |
| MicroPython's core | 294 KB | 100.8, with `-biglink` | 61.6 | 39% less |
| MicroPython with more modules | 453 KB | 154.7, with `-biglink` | 81.4 | 47% less |

About six seconds of each go to loading the linker, which is 82 KB, and Acorn's 74 KB. The times are of a machine emulated by Beebium.
Neither linker has been timed on a real one.

| | Acorn's `link` 1.12 | panlink |
|---|---|---|
| Large programs | need `-biglink` from about 300 KB | no option needed |
| A program with a procedure of the same name as one in a library | refused, if a third module uses it | the program's is used, with a warning |
| The same name with other capitals, in objects where capitals matter | may not be found | found |
| Libraries in `PanosLib` | `Link$Lib` must name each | found without that too |
| Absolute programs, loading everything (`-force`) | yes | no |
| Runs on | Panos | Panos, Linux, macOS, Windows |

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

On Panos, `tests/run-panos.py` installs panlink from one of its packages on a BBC Micro emulated by
[Beebium](https://pypi.org/project/beebium-server/), and uses it there. Among other things, panlink links itself, and the program must be the
same as the one that it makes on this computer, and as the one that Acorn's linker makes. See the next section first.

## Building it for Panos

    tools/build-panos.sh
    uv run --locked python tools/make-panos-discs.py build/panos/panlink.rif build/downloads
    uv run --locked python tests/run-panos.py build/downloads/panlink-*-panos.ssd        # and .adl, .zip

The first downloads a release of PCC's cross-compiler, takes Acorn's libraries from the disc of Beebium's emulated machine, compiles
panlink, and links it with itself. The second makes the floppies and the zip.

On Panos, memory is short. So panlink reads every file twice, one module at a time: first for the names of all modules, and then for the
contents of those that are in the program. Nothing is in memory twice. `core/` is the linker, with the command line for modern computers in
`plmain.c`, and `panos/plpanos.c` is the one for Panos.

## Releases

    uv run bump-my-version bump minor
    git push --follow-tags

GitHub Actions then runs all the tests, and if they pass, publishes a release with everything that they made and tried.

## Licence

MIT: see [LICENSE](LICENSE).
