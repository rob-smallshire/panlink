$ .key Dir[adfs::0.$.panlink],Lib[adfs::0.$.PanosLib],From[@FROM@]
$ . Copy panlink from its floppy to a hard disc, and the example to adfs::0.$.panlink:
$ .    @FROM@.install
$ . or the example to another directory:
$ .    @FROM@.install -dir adfs::0.$.work.link
$ . or with the floppy in drive 1:
$ .    @FROM1@.install -from @FROM1@
$ copy <From>.panlink-rif -to <Lib>.panlink-rif -force
$ create -dir <Dir>
$ copy <From>.readme-txt,<From>.licence-txt -to <Dir> -force
$ copy <From>.hello-s,<From>.hello-aof -to <Dir> -force
$ set dir <Dir>
$ .echo panlink is installed. Its example is in <Dir>, now the current directory.
