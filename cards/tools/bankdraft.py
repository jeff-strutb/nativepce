#!/usr/bin/env python3
"""bankdraft.py -- the assembly of routines of the card's programs, drafted from the image with names.

    python3 cards/tools/bankdraft.py OUT.s FILE.c name:bank:start:end ...   (hex; end exclusive)

Run from the repo's root. Each routine's header is copied from its @card comment in FILE.c; operands are
named from config/symbols.csv (Name+n inside an array of config/records.csv), calls from the @card tags
under src/, and branch targets name_atN. OUT.s is written whole: give every routine it is to hold.
"""
import sys, re, csv, glob, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import huc
rom=open('references/[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce','rb').read()
zp={}; ab={}
for row in csv.DictReader(l for l in open('cards/super-3.0-j/config/symbols.csv') if not l.startswith('#')):
    a=int(row['addr'],16)
    (zp if row['kind']=='zp' else ab).setdefault(a,row['name'])
# extents of the arrays and wide fields, for Name+n
span={}
for l in open('cards/super-3.0-j/config/records.csv'):
    f=l.rstrip('\n').split(',')
    if f[0]!='member': continue
    m=re.match(r'u8\[(\d+)\]',f[3]); n=int(m[1]) if m else {'u16le':2,'u16be':2,'u24le':3,'u24be':3}.get(f[3],1)
    sym=f[5].split('|')[0]
    if n>1 and sym: span[sym]=n
span.update({'CardUserTimerVector':2,'CardUserVsyncVector':2})
def named(table,a):
    if a in table: return table[a]
    for base,name in table.items():
        if name in span and base<a<base+span[name]: return f'{name}+{a-base}'
    return None
# routine names: every @card tag already filed, and the ones asked for
funcs={}
for f in glob.glob('cards/super-3.0-j/src/*.c'):
    for m in re.finditer(r'@card ([0-9A-F]{2}):([0-9A-F]{4}) (\w+)',open(f).read()):
        funcs[(int(m[1],16),int(m[2],16))]=m[3]
out=sys.argv[1]; cfile=sys.argv[2]
ctext=open(cfile).read()
blocks=[]
for spec in sys.argv[3:]:
    n,b,s,e=spec.split(':'); blocks.append((n,int(b,16),int(s,16),int(e,16)))
def off(b,a): return b*0x2000+(a&0x1fff)
# labels
labels={}
for n,b,s,e in blocks:
    a=s; starts=[]
    while a<e:
        starts.append(a); a+=huc.decode(rom,off(b,a),a)[0]
    assert a==e,(n,hex(a),hex(e))
    for a in starts:
        ln,name,mode,ops,t=huc.decode(rom,off(b,a),a)
        tgt=ops[-1] if mode in('rel','zrel') else t
        if tgt is not None and (b,tgt) not in funcs:
            labels[(b,tgt)]=None
known=dict(labels)
# a label is named by the block that holds it
for n,b,s,e in blocks:
    k=0
    for key in sorted(labels):
        if key[0]==b and s<key[1]<e:
            labels[key]=f'{n}_at{k}'; k+=1
# labels already in filed assembly
asmlab={}
for f in glob.glob('cards/super-3.0-j/asm/*.s'):
    if f.endswith(out.split('/')[-1]): continue
def target(b,a):
    if a<0x4000 and a in ab: return ab[a]
    if (b,a) in funcs: return funcs[(b,a)]
    if 0xE000<=a:
        if (0,a) in funcs: return funcs[(0,a)]
        if a in ab: return ab[a]
        raise SystemExit(f'no name for call target {a:04X}')
    if labels.get((b,a)): return labels[(b,a)]
    # a call into a window the code has just mapped another bank into (bank 04's TAM #$40 of bank 1 before
    # JSR $CB30): the one filed routine at that run address, if there is only one
    other=[n for (ob,oa),n in funcs.items() if oa==a and ob!=b]
    if len(other)==1: return other[0]
    raise SystemExit(f'no label for {b:02X}:{a:04X}')
def operand_addr(a,iszp):
    if iszp:
        n=named(zp,a)
    else:
        n=named(ab,a)
        if n is None and 0x2000<=a<0x2100:
            z=named(zp,a-0x2000)
            if z: n='ZeroPage+'+z
    if n is None: raise SystemExit(f'no name for {"zp " if iszp else ""}{a:04X}')
    return n
asm=[]
for n,b,s,e in blocks:
    m=re.search(r'/\*\n( \* @card %02X:%04X %s\n(?:.*\n)*?) \*/\n'%(b,s,n),ctext)
    if not m: raise SystemExit('no C header for '+n)
    for l in m[1].split('\n')[:-1]:
        asm.append(';'+l[2:])
    asm.append(n+':')
    a=s
    while a<e:
        if (b,a) in labels and labels[(b,a)] and a!=s: asm.append(labels[(b,a)]+':')
        ln,name,mode,ops,t=huc.decode(rom,off(b,a),a)
        Z=lambda v:'z:'+operand_addr(v,True)
        A=lambda v:'a:'+operand_addr(v,False)
        if mode=='imp': o=''
        elif mode=='acc': o=' a'
        elif mode=='imm': o=f' #${ops[0]:02X}'
        elif mode=='zp': o=' '+Z(ops[0])
        elif mode=='zpx': o=' '+Z(ops[0])+',x'
        elif mode=='zpy': o=' '+Z(ops[0])+',y'
        elif mode=='izp': o=f' ({operand_addr(ops[0],True)})'
        elif mode=='izx': o=f' ({operand_addr(ops[0],True)},x)'
        elif mode=='izy': o=f' ({operand_addr(ops[0],True)}),y'
        elif mode=='abs': o=' '+(target(b,t) if t is not None else A(ops[0]))
        elif mode=='abx': o=' '+A(ops[0])+',x'
        elif mode=='aby': o=' '+A(ops[0])+',y'
        elif mode=='ind': o=f' ({operand_addr(ops[0],False)})'
        elif mode=='iax': o=f' ({operand_addr(ops[0],False)},x)'
        elif mode=='rel': o=' '+target(b,ops[0])
        elif mode=='zrel': o=f' {operand_addr(ops[0],True)},{target(b,ops[1])}'
        elif mode=='blk': o=f' {operand_addr(ops[0],False)},{operand_addr(ops[1],False)},${ops[2]:04X}'
        elif mode=='tzp': o=f' #${ops[0]:02X},{Z(ops[1])}'
        elif mode=='tzx': o=f' #${ops[0]:02X},{Z(ops[1])},x'
        elif mode=='tab': o=f' #${ops[0]:02X},{A(ops[1])}'
        elif mode=='tax': o=f' #${ops[0]:02X},{A(ops[1])},x'
        if name=='tma' and ops[0]&(ops[0]-1): asm.append(f'    .byte $43,${ops[0]:02X}')
        else: asm.append(f'    {name}{o}')
        a+=ln
    asm.append('')
open(out,'w').write('\n'.join(asm))
