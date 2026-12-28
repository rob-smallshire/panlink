"""Write images from docs/acorn-relocatable-image-format.md alone, with no linker: handmade.py DIRECTORY

"good" prints abcdefghijklmnop on Panos, with ! for a check that fails, and so does "noesc". The others must be refused.
Copy each there as NAME-rif. It needs panasm, in ~/Code/panasm or PANASM_DIRPATH.
"""
import os, struct, subprocess, sys
from pathlib import Path
P=Path(sys.argv[1]); (P/"files").mkdir(parents=True,exist_ok=True); up=lambda n,g:(n+g-1)//g*g
CONST,MODULE,PURE,READ,WRITE,UNINIT,PROC,DATA=range(8)
tests=[ # code that leaves 1 in r4 if all is well
"cxp ext(1)\n cmpd 42,r0\n seqd r4",                       # a link to a procedure
"addr ext(2),r1\n cmpd H'11223344,0(r1)\n seqd r4",        # pure
"addr ext(3),r1\n cmpd H'55667788,0(r1)\n seqd r4",        # read-only
"addr ext(4),r1\n cmpd H'0ABCDEF0,0(r1)\n seqd r4",        # writeable
"addr ext(5),r1\n cmpqd 0,0(r1)\n seqd r4\n cmpqd 0,60(r1)\n seqd r5\n andd r5,r4", # uninitialised, and zero
"addr ext(6),r1\n cmpqd 0,r1\n sned r4",                                # data of Panos
"addr ext(7),r1\n cmpd 12345,r1\n seqd r4",                             # constant
"cmpd H'0ABCDEF0,0(sb)\n seqd r4",                         # static base
"cxpd 4(sb)\n cmpd 42,r0\n seqd r4",                       # place: procedure
"addr ext(3),r1\n movd 4(r1),r1\n cmpd H'11223344,0(r1)\n seqd r4", # place in read-only: pure
"movd 8(sb),r1\n cmpd H'55667788,0(r1)\n seqd r4",         # place: read-only
"addr ext(3),r1\n movd 8(r1),r1\n cmpd H'0ABCDEF0,0(r1)\n seqd r4", # place: writeable
"addr ext(5),r1\n cmpd 12(sb),r1\n seqd r4",                            # place: uninitialised
"addr ext(0),r1\n cmpd 16(sb),r1\n seqd r4",                            # place: Panos's procedure, the same as by the link
"addr ext(6),r1\n cmpd 20(sb),r1\n seqd r4",                            # place: Panos's data
"cmpd 77,24(sb)\n seqd r4",                                # the handler was called before
]
asm=" .org 0\nhandler: enter [],0\n movd 77,24(sb)\n movqd 0,r0\n exit []\n rxp 16\nmain: enter [r4,r5],0\n"
for i,t in enumerate(tests):
    asm+=f" {t}\n movd {ord('a')+i},r0\n cmpqd 0,r4\n bne ok{i}\n movd 33,r0\nok{i}: movd r0,tos\n cxp ext(0)\n"
asm+=" movd 10,tos\n cxp ext(0)\n movqd 0,r0\n exit [r4,r5]\n rxp 0\n .align 4\nm2: nop\n nop\nproc: addr ext(0),r0\n cmpd 99,r0\n bne bad\n movd 42,r0\nbad: rxp 0\n .align 4\nconst: .double H'11223344\ndone: nop\n"
(P/"t.s").write_text(asm)
o=subprocess.run(["uv","run","--quiet","--project",os.environ.get("PANASM_DIRPATH",str(Path.home()/"Code/panasm")),"panasm","asm",str(P/"t.s"),"-o",str(P/"t.bin"),"-l",str(P/"t.lst")],capture_output=True,text=True)
if o.returncode: sys.exit(o.stdout+o.stderr)
import re
pure=(P/"t.bin").read_bytes(); lst=(P/"t.lst").read_text()
def label(n):
    m=re.search(rf"^([0-9A-F]{{6}}) .*\b{n}:",lst,re.M); assert m,n; return int(m[1],16)
L={n:label(n) for n in("handler","main","m2","proc","const")}
def names(*ns):
    b,at=b"\0\0\0\0",{}
    for n in ns: at[n]=len(b)//4; e=bytes([len(n)])+n.encode(); b+=e+b"\0"*(up(len(e),4)-len(e))
    return b,at
def build(name,kind=0,trim=False,magic=0x22331480,readsize=12,nextmode=0,badlink=False,extra=b"",slack=0xC9C9C9C9):
    st,at=names("IO","WriteByte","Store","CurrentHeapEnd"); sym=lambda m,n:at[m]<<16|at[n]
    read=struct.pack("<3I",0x55667788,L["const"],0)+b"\0"*(readsize-12)
    write=struct.pack("<7I",0x0ABCDEF0,(L["proc"]-L["m2"])<<16|2,0,0,sym("IO","WriteByte"),sym("Store","CurrentHeapEnd"),0)
    links=[(0,0)]*3+[(MODULE,L["handler"]<<16|1),
      (PROC,sym("IO","WriteByte")),(MODULE,(L["proc"]-L["m2"])<<16|2),(PURE,L["const"]),(READ,0),(WRITE,0),(UNINIT,0),(DATA,sym("Store","CurrentHeapEnd")),(CONST,12345)]
    if badlink: links[4]=(MODULE,9)
    b2=len(links)+4; links+=[(0,0)]*4+[(CONST,99)]
    mods=[((WRITE,0),(READ,len(read)+16),(PURE,0)),((UNINIT,0),(READ,len(read)+4*b2),(PURE,L["m2"]))]
    nib=lambda v,n:bytes(sum((v[i+j] if i+j<len(v) else 0)<<4*j for j in(0,1)) for i in range(0,n,2))
    mt=nib([x for m in mods for x in(*(k for k,_ in m),nextmode)],up(len(mods),2)*4); lt=nib([k for k,_ in links],up(len(links),8))
    nreloc=7; pre=128+len(mt)+len(lt)+4*nreloc+len(st); sec=pre+16*len(mods); rd=sec+up(len(pure),16); wr=rd+up(len(read)+4*len(links),16)
    places=[wr+4, rd+4, wr+8, rd+8, wr+12, wr+16, wr+20]
    pad=lambda b:b+b"\0"*(up(len(b),16)-len(b))
    h=struct.pack("<16I",magic,L["main"]<<16|1,len(mods),len(links),1,1,1,1,1,1,1,len(st),len(pure),len(read),len(write),61)+struct.pack("<16I",kind,*[0]*15)
    b=h+mt+lt+struct.pack("<7I",*places)+st+b"".join(struct.pack("<4I",*(v for _,v in m),slack) for m in mods)+pad(pure)+pad(read+b"".join(struct.pack("<I",v) for _,v in links))+pad(write)
    b+=extra
    (P/"files"/name).write_bytes(b); return b
build("good"); build("noesc",kind=1); build("driver",kind=2); build("system",kind=3); build("magic",magic=0x22331481)
build("longer",extra=b"\0"*16); build("oddread",readsize=14); build("nextmod",nextmode=2); build("badmod",badlink=True)
print({k:hex(v) for k,v in L.items()},len(pure))
