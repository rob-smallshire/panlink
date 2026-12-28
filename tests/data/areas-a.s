        .program
start:  enter [],0
        cmpd 1234,ro+4
        bne bad
        cmpqd 0,un+8
        bne bad
        addr con,r0
        cmpd 77,r0
        bne bad
        movd ro+8,r1
        cmpd 1234,0(r1)
        bne bad
        cmpqd 0,shared+4
        bne bad
        cxp other
        movd table,ptr
        movzbd 'k',tos
        cxpd ptr
        movqd 0,r0
        br out
bad:    movzbd '!',tos
        cxp wb
        movqd 0,r0
out:    exit []
        rxp 0
        .area rodata, READONLY
ro:     .double 1, 1234, ro+4
        .area space, NOINIT
un:     .blkd 7
        .static
ptr:    .double 0
table:  .descriptor wb
        .double un+4, shared+8, ro
        .comm shared, 40, two, 12
        .importp wb = 'IO':'WriteByte'
        .import con
        .importp other
        .entry start
