"""draft.py SPEC -- assembly blocks of the card's routines, drafted from the image with names. Run from cards/super-3.0-j/.

SPEC is Python: BANK; ASM (the file the blocks are appended to); C (a C file, or None) whose lines `//@@name` become
the routine's header comment; ROUTINES = [(start, end, name, [header lines of at most 130 characters])]. Optional:
LABELS {run address: name} for targets in code not filed yet, ABS {address: name}, SPAN (name+k reach, default 4).
Operand names come from config/symbols.csv; branch targets become name_atN. An operand with no name stops it.
The C is written by hand: the headers are all this puts there.
"""
import sys,re,glob,csv
sys.path.insert(0,'../tools'); import huc
buf=open("../../references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce",'rb').read()
spec={}; exec(open(sys.argv[1]).read(),spec)
BANK=spec['BANK']; R=spec['ROUTINES']
for h in [l for s,e,n,hd in R for l in hd]: assert len(h)<=130,h
zp={};ab={}
for r in csv.DictReader(open('config/symbols.csv')):
    (zp if r['kind']=='zp' else ab).setdefault(int(r['addr'],16),r['name'])
ab.update(spec.get('ABS',{}))
labels={}
for f in glob.glob('asm/*.s'):
    for l in open(f):
        m=re.match(r'; @card (\w\w):(\w{4}) (\w+)',l)
        if m:
            b,a=int(m.group(1),16),int(m.group(2),16)
            if b==BANK or b==0: labels[a]=m.group(3)
for s,e,n,h in R: labels[s]=n
labels.update(spec.get('LABELS',{}))
def sym(v,off_ok=True):
    if v in ab: return ab[v]
    if v in labels and v>=0x4000: return labels[v]
    if 0x2000<=v<0x2100 and (v&0xff) in zp: return "ZeroPage+"+zp[v&0xff]
    for k in range(1,spec.get('SPAN',4)):
        if v-k in ab: return f"{ab[v-k]}+{k}"
    if v<0x100: return None
    raise SystemExit(f"no name for ${v:04X}")
def zsym(v):
    if v in zp: return zp[v]
    for k in range(1,4):
        if v-k in zp: return f"{zp[v-k]}+{k}"
    raise SystemExit(f"no zp name ${v:02X}")
out=[]
for s,e,name,hdr in R:
    ins=[];pc=s
    while pc<e:
        d=BANK*0x2000+(pc&0x1fff)
        n,op,mode,ops,t=huc.decode(buf,d,pc); assert op,(hex(pc))
        ins.append((pc,n,op,mode,ops,t)); pc+=n
    assert pc==e,(name,hex(pc))
    local=sorted({i[5] for i in ins if (i[3] in('rel','zrel') or (i[2] in('jmp','jsr') and i[3]=='abs')) and i[5] not in labels and s<=i[5]<e})
    lab={a:f"{name}_at{k}" for k,a in enumerate(local)}
    def tgt(a):
        if a in lab: return lab[a]
        if a in labels: return labels[a]
        raise SystemExit(f"{name}: no label ${a:04X}")
    lines=[f"{name}:"]
    for pc,n,op,mode,ops,t in ins:
        if pc in lab: lines.append(lab[pc]+":")
        if mode=='rel': x=f"{op} {tgt(t)}"
        elif mode=='zrel': x=f"{op} {zsym(ops[0])},{tgt(t)}"
        elif op in('jsr','jmp') and mode=='abs': x=f"{op} {tgt(t)}"
        elif mode in('zp','zpx','zpy'): x=f"{op} z:{zsym(ops[0])}"+{'zp':'','zpx':',x','zpy':',y'}[mode]
        elif mode in('izp','izx','izy'): x=f"{op} "+{'izp':'({})','izx':'({},x)','izy':'({}),y'}[mode].format(zsym(ops[0]))
        elif mode in('abs','abx','aby'): x=f"{op} a:{sym(ops[0])}"+{'abs':'','abx':',x','aby':',y'}[mode]
        elif mode in('ind','iax'): x=f"{op} ({sym(ops[0])}"+(")" if mode=='ind' else ",x)")
        elif mode=='blk': x=f"{op} "+",".join([sym(ops[0]),sym(ops[1]),f"${ops[2]:04X}"])
        elif mode=='tzp': x=f"{op} #${ops[0]:02X},z:{zsym(ops[1])}"
        elif mode=='tzx': x=f"{op} #${ops[0]:02X},z:{zsym(ops[1])},x"
        elif mode=='tab': x=f"{op} #${ops[0]:02X},a:{sym(ops[1])}"
        elif mode=='tax': x=f"{op} #${ops[0]:02X},a:{sym(ops[1])},x"
        else: x=huc.ca65(op,mode,ops)
        lines.append("    "+x)
    head=[f"@card {BANK:02X}:{s:04X} {name}"]+hdr
    out.append("".join(f"; {h}\n" for h in head)+"\n".join(lines)+"\n")
    if spec.get('C'):
        c=open(spec['C']).read()
        key=f"//@@{name}\n"; assert key in c,key
        c=c.replace(key,"/*\n"+"".join(f" * {h}\n" for h in head)+" */\n")
        open(spec['C'],'w').write(c)
open(spec['ASM'],'a').write("\n"+"\n".join(out))
print(len(out),"blocks")
