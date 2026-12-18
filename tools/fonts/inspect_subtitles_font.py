with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    data = f.read()

pos = 0
while pos < len(data):
    if 32 <= data[pos] <= 126:
        end = pos
        while end < len(data) and 32 <= data[end] <= 126:
            end += 1
        if end - pos >= 2:
            print(f"[{pos:04x}] {data[pos:end].decode('latin1')}")
            pos = end
            continue
    pos += 1
