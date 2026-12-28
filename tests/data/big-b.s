        .program
other:  enter [],0
        movzbd 'c',tos
        cxp wb
        cxp far
        exit []
        rxp 0
        .importp wb = 'IO':'WriteByte'
        .importp far
        .exportp other
