"""Read stock PE; print narrowly scoped camera evidence, no game modifications.

Use --disasm ADDRESS [BYTES] or --tables. Keep raw output outside the repository.
"""
import argparse, struct
from pathlib import Path
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

parser=argparse.ArgumentParser()
parser.add_argument('--disasm', nargs='+')
parser.add_argument('--tables', action='store_true')
parser.add_argument('--refs', nargs='+')
parser.add_argument('--calls', nargs='+')
args=parser.parse_args()
exe=Path(r'C:\Program Files (x86)\Steam\steamapps\common\Darkness II\DarknessII.exe')
pe=pefile.PE(str(exe)); base=pe.OPTIONAL_HEADER.ImageBase
def read(va,n): return pe.get_data(va-base,n)
def u32(va): return struct.unpack('<I',read(va,4))[0]
text=next(s for s in pe.sections if s.Name.startswith(b'.text'))
lo=base+text.VirtualAddress; hi=lo+text.Misc_VirtualSize
cs=Cs(CS_ARCH_X86,CS_MODE_32)
if args.disasm:
    va=int(args.disasm[0],16); n=int(args.disasm[1],0) if len(args.disasm)>1 else 180
    for i in cs.disasm(read(va,n),va): print(f'{i.address:08X} {i.mnemonic:9} {i.op_str}')
if args.tables:
    seen=set()
    for s in pe.sections:
        if not s.Name.startswith((b'.rdata',b'.data')): continue
        data=s.get_data(); start=base+s.VirtualAddress
        for off in range(0,len(data)-0x278,4):
            slots=[struct.unpack_from('<I',data,off+x)[0] for x in (0x234,0x238,0x25c,0x260,0x270)]
            if not all(lo<=p<hi for p in slots): continue
            # Real view accessor candidates return a field pointer, not arbitrary tables.
            ops=list(cs.disasm(read(slots[1],24),slots[1]))
            if not ops or ops[0].mnemonic!='lea' or 'eax, [ecx +' not in ops[0].op_str: continue
            def before_ret(fn):
                body=[]
                for op in cs.disasm(read(fn,512),fn):
                    body.append(op)
                    if op.mnemonic.startswith('ret'): break
                return body
            eyeops=before_ret(slots[2]); setops=before_ret(slots[3])
            if not eyeops or eyeops[-1].mnemonic!='ret' or eyeops[-1].op_str!='4': continue
            if not setops or setops[-1].mnemonic!='ret' or setops[-1].op_str!='4': continue
            fovops=list(cs.disasm(read(slots[4],160),slots[4]))
            body=[]
            for op in fovops:
                body.append(op)
                if op.mnemonic.startswith('ret'): break
            # FOV can be a long derived implementation; do not assume a tiny accessor.
            if not any(op.mnemonic in ('movss','movaps','fld') for op in eyeops): continue
            key=tuple(slots)
            if key in seen: continue
            seen.add(key)
            print(f'VT {start+off:08X}', ' '.join(f'{x:08X}' for x in slots))
            for name,fn in zip(('SetView','GetView','GetEye','SetEye','GetFov'),slots):
                print(' ',name, '; '.join(f'{i.mnemonic} {i.op_str}' for i in cs.disasm(read(fn,32),fn)))
if args.refs:
    for item in args.refs:
        target=int(item,16); print(f'References to {target:08X}')
        needle=struct.pack('<I',target)
        for s in pe.sections:
            if s.Name.startswith(b'.text'): continue
            data=s.get_data(); start=base+s.VirtualAddress; off=-1
            while True:
                off=data.find(needle,off+1)
                if off<0: break
                address=start+off
                nearby=[]
                for at in range(max(start,address-12),address+16,4):
                    ptr=u32(at)
                    try:
                        raw=read(ptr,100).split(b'\0')[0]
                        label=raw.decode('ascii') if len(raw)>2 and all(32<=b<127 for b in raw) else ''
                    except Exception: label=''
                    nearby.append(f'{at:08X}:{ptr:08X} {label}')
                print('  '+' | '.join(nearby))
if args.calls:
    data=text.get_data()
    for item in args.calls:
        target=int(item,16); matches=[]
        for off in range(len(data)-5):
            if data[off]==0xe8 and lo+off+5+struct.unpack_from('<i',data,off+1)[0]==target:
                matches.append(f'{lo+off:08X}')
        print(f'Calls to {target:08X}:', ' '.join(matches))
