con:    .equ 77
        .area rodata, READONLY
rtwo:     .byte 1,2,3
        .area wide
        .align 16
        .double rtwo, shared
        .comm shared, 60
        .program
other:  enter [],0
        movzbd 'o',tos
        cxp wb
        exit []
        rxp 0
        .static
        .byte 1
        .importp wb = 'IO':'WriteByte'
        .export con
        .exportp other
