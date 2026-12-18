import os

with open(r"C:\Users\Trilex\Darkness2VR\test-output\languages_test\Languages.cl", "rb") as f:
    data = f.read()

chars = set(data)
used_ascii = set([chr(b) for b in chars if 32 <= b <= 126])
all_ascii = set([chr(i) for i in range(32, 127)])
unused = sorted(all_ascii - used_ascii)
print("Unused ASCII characters in entire Languages.cl:", unused)

# Look for specific symbols:
for c in ['~', '`', '^', '|', '<', '>', '{', '}', '[', ']', '$', '%', '*', '@', '#']:
    count = data.count(c.encode('latin1'))
    print(f"Char '{c}': count = {count}")
