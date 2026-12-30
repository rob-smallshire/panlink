; hello.s: print a line with Panos's own procedure, WriteByte of its module IO.
;
;   panlink hello
;   hello
;
; links hello-aof, the object made from this by panasm, to the program hello-rif, and runs it.

        .program

start:  enter   [r7], 0
        addr    message, r7
next:   movzbd  0(r7), r0
        cmpqd   0, r0
        beq     done
        movd    r0, tos
        cxp     write           ; Panos's procedures remove their arguments
        addqd   1, r7
        br      next
done:   movqd   0, r0           ; the result: no error
        exit    [r7]
        rxp     0

message: .byte  'Hello from a program linked by panlink', 10, 0

        .importp write = 'IO':'WriteByte'
        .entry  start
