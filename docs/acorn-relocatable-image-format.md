# Acorn's Relocatable Image Format (RIF)

A `-rif` file is a program for Panos: Acorn's linker makes it from object files in
Acorn Object Format (AOF), and Panos's module Loader puts it in memory, links it to Panos and
starts it. We know of no description of the format by Acorn. The *Guide to Operations* (8.5.5, 8.5.7) only names it, and says that
such a file can be loaded at any address and refer to Panos by name. This note says enough to read, write and link images.

## Sources, and how this was checked

- **AOF84**: Acorn's own description of the object format, which says little about images.
- **RIFBT**: `rif.bt` 0.1, a template for the 010 Editor by Andrew McRae (fesh0r), in n32dis's `docs/010 Templates/` (MIT licence).
  The layout and the names of the header's fields are from there.
- **LOADER**: the Loader of Panos 1.40, module 19, decompiled to C by Daniel Jameson, in `panos/loader*.c` of
  <https://github.com/drdpj/panos> at `43efdde` (MIT licence). The checks and what is done with each field are from there. Addresses
  such as `03F26` are offsets in Panos 1.40's code, as that source gives them.
- **Images**: 36, of which 28 are Acorn's, from the hard disc of Panos 1.40, and 8 are linked by Acorn's linker V1.12/02 from the
  objects of PCC and panasm. `tools/readrif.py` reads each to exactly its last byte.
- **On Panos**: `tools/handmade.py` writes images from this note alone, without a linker. Panos 1.40, on Beebium's emulated
  32016, ran one that uses every way of relocating a word, a handler, two modules and every section. All 16 of its checks passed.
  It also refused the malformed ones, as noted below. Nothing here was tried on a real machine.

"Always" below means in all 36 images. What only Acorn's linker does, and the Loader doesn't need, is under
[What Acorn's linker does](#what-acorns-linker-does).

## Overview

An image has four sections. In memory they are one after another, each starting at a multiple of 16 bytes, except that the last may
be elsewhere:

| Section | Holds | In the file |
|---|---|---|
| pure | code and constants, never changed by the Loader | yes |
| read-only | constants with addresses in them, then all the link tables | yes |
| writeable | variables with initial values | yes |
| uninitialised | variables that start as zero | only its size |

Every address in the file is an offset from the start of one of the sections, and the file says which. The Loader adds the address
of the section.

All numbers are little-endian words of 32 bits unless noted. The file is, in this order, with nothing between the parts:

| Part | Size in bytes |
|---|---|
| Header | 128 |
| Kinds of the module table's words | 2 × modules, up to a multiple of 4 |
| Kinds of the link tables' words | ½ × links, up to a multiple of 4 |
| Places: seven lists of words to relocate | 4 × the sum of the seven counts |
| Names | names size |
| Module table | 16 × modules |
| Pure section | pure size, up to a multiple of 16 |
| Read-only section | read-only size + 4 × links, up to a multiple of 16 |
| Writeable section | writeable size, up to a multiple of 16 |

The sum must be exactly the length of the file, or the Loader says `Invalid image`. The padding is always zero.

## Header

| Offset | Field | Notes |
|---|---|---|
| 0 | magic | `22331480` hexadecimal: the bytes `80 14 33 22` |
| 4 | entry | the procedure to start, as a descriptor (kind 1 below) |
| 8 | modules | entries in the module table: 1 to 4096 |
| 12 | links | words in all the link tables together: at least 4 |
| 16 to 40 | places, seven counts | for kinds 1 to 7, in that order |
| 44 | names size | a multiple of 4 |
| 48 | pure size | any number |
| 52 | read-only size | without the link tables; a multiple of 4 |
| 56 | writeable size | any number |
| 60 | uninitialised size | any number. The Loader rounds it up to a multiple of 4 |
| 64 | purpose | 0 a program; 1 a program that ESCAPE doesn't end; 2 a device driver; 3 a system image. RIFBT has it as reserved, and it is 0 in all 36 |
| 68 to 124 | reserved | always 0, and the Loader doesn't look |

The Loader (`0405D` to `044F5`) checks what the notes say, that the file's length is a multiple of 4 and at least 156, and that the
purpose is at most 3. It refuses to run purposes 2 and 3, with errors 7 and 6. Their messages are wrong: see acorn-32016-notes,
issue 9.

## The kinds of a word

Everything that is relocated has a kind, which says what the word in the file means and what it becomes:

| Kind | Name | In the file | In memory |
|---|---|---|---|
| 0 | constant | any value | the same |
| 1 | procedure of the image | low half: a module's number, **from 1**. High half: offset from that module's program base | a descriptor for `CXP` and `CXPD`: the number becomes the address of the module's real entry |
| 2 | pure | offset in the section | address |
| 3 | read-only | offset in the section | address |
| 4 | writeable | offset in the section | address |
| 5 | uninitialised | offset in the section | address |
| 6 | procedure of Panos | high half: where its module's name is. Low half: where its own name is | its descriptor |
| 7 | data of Panos | the same as 6 | its value, usually an address |

Places of names are in words from the start of the names, so the names can't take more than 256 KB.

For the words of the module table and the link tables the kinds are in two tables of 4-bit numbers, the first in the low half of the
first byte. Unused ones at the end of a table are 0. Other words are listed by their places.

## Places

There are seven lists, one after another, for kinds 1 to 7. Each word is where in the **file** a word to relocate is: an offset from the
start of the file, not of a section. The word itself is as in the table above.

- A place must be in the read-only section, the link tables or the writeable section. The Loader refuses one before the read-only section,
  as code in `store:` is used where it is and mustn't change.
- It needn't be a multiple of 4, although it always is, and the lists needn't be in order: they aren't in some of Acorn's images.
- An error in this part is lost: the rest of the places aren't relocated and the program starts (`03F26`; acorn-32016-notes, issue 20).
  So a linker must get them right, and it is safer to name things of Panos in a link table, where a missing one is reported.

## Names

A name is a byte with its length and then its characters, with zeros up to a multiple of 4 bytes. Case matters. The first name is always
the empty one, in one word of zeros, so that no real name is at place 0; the Loader doesn't need this. A name may be there more
than once.

Names are only for things of Panos: kinds 6 and 7 need two, a module's and that of something in it, such as `IO` and `BlockWrite`.
The Loader looks in what running programs have declared, and then in Panos (`03428` to `03AA5`). In a procedure's name an X at the front
asks for the version that signals its errors, so that `XBlockWrite` is found under `BlockWrite`. A name that isn't found gives error 1 for
the module, 2 for a procedure or 3 for data, and the program isn't run, unless it is in a place (above).

The only data that a program's link tables use in these images is `CurrentHeapEnd` in `Store`. Configure's places also use one called
`data` in several modules.

## Module table

Each entry has the four words of the 32016's own (ISR 2-23 [pdf 34]), but the real entries are elsewhere, in the first 64 KB of memory.
The Loader makes them from these:

| Word | Holds | Kind |
|---|---|---|
| 0 | static base | any. Usually 4 or 5 |
| 1 | link base | always 3 |
| 2 | program base | always 2 or 3, and in Lisp also 4 |
| 3 | 0 | must be 0: the Loader keeps the address of the real entry here |

Bases needn't be aligned, but a link base always is a multiple of 4, as the tables are.

A descriptor has only 16 bits for an offset, so a module with more than 64 KB of code has several entries, one after another, with the same static base and
link base, and program bases 64 KB apart. The Loader takes entries next to each other with the same link base for one module. LLbe has
such a module, with program bases `4F0` and `104F0`.

## Link tables

The tables are at the end of the read-only section, one for each module. Four words belong to a module *before* its link base:

| Word | Holds |
|---|---|
| −4, −3, −2 | always 0 |
| −1 | the module's condition handler, a descriptor (kind 1), or 0 if it has none |
| 0 and up | what the module refers to: `EXT(n)` and `CXP n` |

These are the entries −1 to −4 that AOF84 reserves without saying why. The Loader reads word −1 for **every** module (`03AA5`), so they
must be there even for one without links. This is also why an image has at least four links. If an object uses indices below −4, they go before these.

If there is a handler, the Loader calls it before the program with request 0 (start), and after it with request 1 (stop). It has four
arguments, the request and three zeros, and removes them itself (`RXP 16`). If it returns a negative number at the start, the program isn't run.
The object format's "define handler" command sets it.

## Loading

1. The file is read into a block at a multiple of 16 bytes, or used where it is if it is in `store:`.
2. The header and the length are checked, and a real module table entry is allocated for each module.
3. The module table, the link tables, the places and the entry are relocated, in that order.
4. The sections are moved down over the header and the tables, so these take no memory in the end. The uninitialised section goes after the
   writeable one if it fits in what the file took, and has a block of its own if not. It is then cleared.
5. The handlers are called, and then the entry, as a procedure without arguments. Its result is the program's.

So a program needs its file's length of memory, and more only if the uninitialised section is larger than the header and tables.

## What Acorn's linker does

From the images and maps of V1.12/02. panlink does the same, and its images of 19 programs are those of Acorn's linker, byte for byte.
A linker can do otherwise.

- Modules are in the order of the files, and in a library in the order in which they stand there, whatever needed them first. This is the
  order of the module table, and of the areas in each group and of the link tables.
- Areas are put together in groups: those with the same flags and alignment, except that the flag for "no relocation" makes no difference. A
  common area is a group of its own. In a section, groups with a larger alignment come first, and otherwise in the order in which the first
  area of each was met. Each area starts at its alignment.
- Areas that are read-only go in the pure section if they are position-independent, and in the read-only one if not. Others go in the
  uninitialised section if their flags say that they have no contents, and in the writeable one if not. A common area is writeable if any module
  gives it contents.
- The table of a module's links, with the four words before it, takes a multiple of 8 bytes. The size of the writeable section is a multiple of 16.
- So the uninitialised section is empty in what we linked from C, whose variables are all in one area with contents. FORTRAN 77 does use it.
- A module's static area gives its static base, even if it is empty.
- Names are in the order in which the commands of the object files first need them, whether for a link or for a place, a procedure's before
  its module's, each once. The empty name comes first. The places in a list are in order too.
- A module without a static base has the constant `876543` for it in three images (PanosData, Lisp and Star). This is probably what AOF84 calls
  "inaccessible store".

Some of Acorn's images, such as Configure, Edit, Star and PanosData, which is Panos itself, differ: the modules' code isn't in the order of the table, and
read-only sections aren't empty. They are written in Modula-2 and may have been made by an older linker.

## Open questions

- What a module whose code area isn't pure should get. Asm32, f77fe and f77cg have program bases in the read-only section.
- What words −4 to −2 of a link table were for. The Loader of 1.40 ignores them.
