PANLINK @VERSION@: a linker for Panos on Acorn's 32016

@INSTALL@

TO LINK A PROGRAM, such as the example hello-aof:

   panlink hello
   hello

makes hello-rif, and runs it. For a program in C from PCC for Panos:

   panlink main,screen pcc,c,pas

links main-aof and screen-aof with the libraries that it needs to
main-rif. Leave out pcc if Acorn's cc compiled it. The options are:

  -image NAME    call the program NAME-rif
  -map           also write a map of the program, main-map, or -map NAME
  -via LIST      LIST-lnk has the names of more objects
  -help          show how to use it
  -identify      print the version

Objects may have wild-cards, such as p*, and are then in alphabetical
order. A library is looked for as you name it, then with the variable
Link$Lib that Panos sets for its own, then in PanosLib. Those in
Link$Lib_List, which is Panos, are always searched, after yours.

INSTEAD OF ACORN'S LINK. The commands are the same but for options that
panlink doesn't have: -force, -absolute, -base, -shortmap, -nolib and
such. -biglink is allowed, and does nothing, as it isn't needed. The
program is the same as Acorn's, byte for byte, wherever Acorn's accepts
the objects. panlink also lets a program replace a procedure of a
library, with a warning, and takes less time for large programs.

It needs 1 MB, and has linked a program of 450 KB in that. It has been
tried in emulation only, with Beebium. If you try it on a real machine,
please open an issue to say how it went.

@CONTENTS@

More, and where to report faults:
https://github.com/rob-smallshire/panlink
