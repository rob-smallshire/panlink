"""Read Acorn relocatable images (RIF) and check them: readrif.py FILE ... See docs/acorn-relocatable-image-format.md."""
import collections, struct, sys
from pathlib import Path
MODES="CONST CODE PURE READ WRITE UNINIT SYMCODE SYMDATA".split()
F="magic entry modules links codeitems pure_r read_r write_r uninit_r symcode_r symdata_r strings pure read write uninit".split()
up=lambda n,g:(n+g-1)//g*g
class Rif:
    def __init__(s,b):
        s.b=b; w=struct.unpack_from("<32I",b); s.h=dict(zip(F,w)); s.reserved=w[16:]; h=s.h; assert h['magic']==0x22331480
        nib=lambda off,n:[(b[off+i//2]>>(4*(i&1)))&15 for i in range(n)]
        p=128; s.mod_modes=nib(p,h['modules']*4); p+=up(h['modules'],2)*2
        s.link_modes=nib(p,h['links']); q=up(h['links'],8)//2; s.link_pad=nib(p,q*2)[h['links']:]; p+=q
        s.relocs=[]
        for m,k in enumerate("codeitems pure_r read_r write_r uninit_r symcode_r symdata_r".split(),1):
            n=h[k]; s.relocs.append(list(struct.unpack_from(f"<{n}I",b,p))); p+=4*n
        s.str0=p; s.strs={}; q=p
        while q<p+h['strings']:
            l=b[q]; s.strs[(q-p)//4]=b[q+1:q+1+l]; q+=up(l+1,4)
        s.str_exact=q==p+h['strings']; p+=h['strings']
        s.image=p; s.mods=[struct.unpack_from("<4I",b,p+16*i) for i in range(h['modules'])]; p+=16*h['modules']
        s.pure0=p; p+=up(h['pure'],16); s.read0=p; s.link0=p+h['read']; s.read_padded=up(h['read']+4*h['links'],16); p+=s.read_padded; s.write0=p; p+=up(h['write'],16); s.end=p
        s.links=list(struct.unpack_from(f"<{h['links']}I",b,s.link0)) if s.link0+4*h['links']<=len(b) else []
if __name__=="__main__":
    status=0
    for name in sys.argv[1:]:
        r=Rif(Path(name).read_bytes()); h=r.h
        kinds=dict(collections.Counter(MODES[k] for k in r.link_modes))
        print(name, "%d modules"%h['modules'], "links", kinds, "places", [len(x) for x in r.relocs], "names", len(r.strs), "length", "ok" if r.end==len(r.b) and r.str_exact else "WRONG")
        status|=r.end!=len(r.b)
    sys.exit(status)
