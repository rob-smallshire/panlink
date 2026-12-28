        .program
start:  enter [],0
        movzbd 'a',tos
        cxp wb
        cxp far
        cxp other
        lxpd far,r0
        movd r0,ptr
        cxpd ptr
        movzbd 10,tos
        cxp wb
        movqd 0,r0
        exit []
        rxp 0
        .blkb 70000
        .align 4
far:    enter [],0
        movzbd 'b',tos
        cxp wb
        exit []
        rxp 0
        .static
ptr:    .double 0
tab:    .descriptor far, wb
        .importp wb = 'IO':'WriteByte'
        .importp other
        .exportp far
        .entry start
        .handler hand
        .program
hand:   movqd 0,r0
        rxp 16
