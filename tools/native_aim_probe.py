"""Read-only, narrowly scoped InventoryController probe for the pinned game build.

No debugger, injection, calls into the game, writes, or general memory dumps.
Only known controller layouts are reported. Field +4 is metadata, not an owner.
"""
import argparse, ctypes as C, ctypes.wintypes as W, json, math, struct

VTS = (0xFD1F20,0xFD58F8,0xFFCA10,0xFFD4B8,0xFFDF40)
K = C.WinDLL('kernel32',use_last_error=True)
K.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD]; K.OpenProcess.restype=W.HANDLE
K.CloseHandle.argtypes=[W.HANDLE]
K.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
class MBI(C.Structure):
    _fields_=[('BaseAddress',C.c_void_p),('AllocationBase',C.c_void_p),('AllocationProtect',W.DWORD),
              ('PartitionId',W.WORD),('RegionSize',C.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]
K.VirtualQueryEx.argtypes=[W.HANDLE,C.c_void_p,C.POINTER(MBI),C.c_size_t]
K.VirtualQueryEx.restype=C.c_size_t

def probe(pid):
    handle=K.OpenProcess(0x410,False,pid) # VM_READ | QUERY_INFORMATION, never VM_WRITE
    if not handle: raise C.WinError(C.get_last_error())
    def read(address,n):
        data=C.create_string_buffer(n); got=C.c_size_t()
        K.ReadProcessMemory(handle,C.c_void_p(address),data,n,C.byref(got))
        return data.raw[:got.value]
    def word(address):
        raw=read(address,4)
        return struct.unpack('<I',raw)[0] if len(raw)==4 else 0
    def floats(address,n):
        raw=read(address,n*4)
        if len(raw)!=n*4:return None
        values=struct.unpack('<'+'f'*n,raw)
        return [round(v,6) if math.isfinite(v) else None for v in values]
    def signature(address,expected): return read(address,len(expected))==expected
    try:
        # Pin layout using both independently identified inventory Lua slots.
        if not signature(0x504810,bytes.fromhex('8d8180000000c3')) or not signature(0x92E940,bytes.fromhex('8a8182050000c3')):
            raise RuntimeError('Unsupported image/layout: inventory accessor signatures differ')
        found=[]; scanned=0; address=0x10000
        import re
        needle=re.compile(b'|'.join(re.escape(struct.pack('<I',v)) for v in VTS))
        while address<0x80000000:
            info=MBI()
            if not K.VirtualQueryEx(handle,C.c_void_p(address),C.byref(info),C.sizeof(info)):break
            start=info.BaseAddress or address; end=start+info.RegionSize
            if end<=address:break
            if info.State==0x1000 and info.Type==0x20000 and not(info.Protect&0x101) and (info.Protect&0xff) in (2,4,8,0x20,0x40,0x80):
                for chunk in range(start,end,2*1024*1024):
                    data=read(chunk,min(end-chunk,2*1024*1024+3)); scanned+=len(data)
                    for match in needle.finditer(data):
                        obj=chunk+match.start()
                        if obj%16:continue
                        vt=word(obj)
                        if word(vt+0x2F0)!=0x504810 or word(vt+0x2F4)!=0x7C2380:continue
                        metadata=word(obj+4); metadataTable=word(metadata)
                        if not 0xF00000<=metadataTable<0x10D0000:continue
                        point=floats(obj+0x40,4)
                        hit=floats(obj+0x60,8)
                        # Reject incidental pointers in reference arrays. This is only
                        # a layout check, NOT proof that a controller belongs to the player.
                        if not point or not hit or None in point or None in hit:continue
                        if any(abs(v)>1e6 for v in point+hit):continue
                        targetRef=word(obj+0x80)
                        avatar=word(word(obj+0x2A8))
                        avatarVT=word(avatar)
                        reciprocal=(avatarVT==0x1001630 and word(word(avatar+0x630))==obj)
                        camera=word(word(avatar+0x62C)) if reciprocal else 0
                        found.append(dict(object=hex(obj),vtable=hex(vt),metadata=hex(metadata),metadataTable=hex(metadataTable),
                            point40=point,hitRecordVectors=hit,
                            targetRef=hex(targetRef),target=hex(word(targetRef)),
                            readyState=word(obj+0x20),reciprocalPlayerOwner=reciprocal,
                            avatar=hex(avatar) if reciprocal else None,
                            viewController=hex(camera) if reciprocal else None,
                            viewControllerVtable=hex(word(camera)) if reciprocal else None,
                            viewAnglesDegrees=floats(camera+0x110,3) if reciprocal else None))
            address=end
        return dict(pid=pid,readOnly=True,scannedMiB=round(scanned/1048576,1),controllers=found)
    finally:K.CloseHandle(handle)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('pid',type=int)
    args=parser.parse_args(); print(json.dumps(probe(args.pid),indent=2))
