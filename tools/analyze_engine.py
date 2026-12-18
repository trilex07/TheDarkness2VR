import pefile, struct, sys

sys.stdout.reconfigure(encoding='utf-8')

pe = pefile.PE(r'C:\Program Files (x86)\Steam\steamapps\common\Darkness II\DarknessII.exe')

def read_str_at_va(va):
    for sec in pe.sections:
        start = pe.OPTIONAL_HEADER.ImageBase + sec.VirtualAddress
        end = start + sec.Misc_VirtualSize
        if start <= va < end:
            data = sec.get_data()
            off = va - start
            raw = data[off:].split(b'\x00')[0]
            if len(raw) > 2 and all(32 <= b <= 126 for b in raw):
                return raw.decode('ascii')
    return ''

data_sec = [s for s in pe.sections if s.Name.startswith(b'.data')][0]
data_data = data_sec.get_data()
data_base = pe.OPTIONAL_HEADER.ImageBase + data_sec.VirtualAddress

for target_va in [0x10b9378, 0x10b9800, 0x10b99d0, 0x10b95a0]:
    off = target_va - data_base - 0x20
    print(f'=== Around {hex(target_va)} ===')
    entries = struct.unpack('<20I', data_data[off:off+80])
    for i, e in enumerate(entries):
        s = read_str_at_va(e)
        s_repr = f' -> "{s}"' if s else ''
        curr = target_va - 0x20 + i*4
        print(f'  {hex(curr)}: {hex(e)}{s_repr}')
