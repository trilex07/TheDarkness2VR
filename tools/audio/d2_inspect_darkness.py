import sys
sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
from tools.audio.d2_translate_pipeline import parse_languages_cl, CL_PATH

entries = parse_languages_cl(CL_PATH)
dark = [e for e in entries if e['speaker'] == 'darkness' or 'darkness' in e['key'].lower()]
print(f"Total Darkness lines: {len(dark)}")

# Categorize
taunts = []
threats = []
feeding = []
general = []

for e in dark:
    t = e['text_en'].lstrip("#; ").strip()
    k = e['key']
    t_low = t.lower()
    if any(w in t_low for w in ['heart', 'eat', 'feed', 'devour', 'meat', 'flesh', 'blood', 'feast']):
        feeding.append((k, t))
    elif any(w in t_low for w in ['pathetic', 'fool', 'coward', 'weak', 'useless', 'worm', 'scum', 'slave', 'mine']):
        taunts.append((k, t))
    elif any(w in t_low for w in ['kill', 'die', 'suffer', 'burn', 'rip', 'tear', 'destroy', 'drown', 'crush']):
        threats.append((k, t))
    else:
        general.append((k, t))

print(f"\n--- FEEDING & GORE ({len(feeding)}) ---")
for k, t in feeding[:10]:
    print(f"[{k}] {t}")

print(f"\n--- TAUNTS & INSULTS ({len(taunts)}) ---")
for k, t in taunts[:10]:
    print(f"[{k}] {t}")

print(f"\n--- THREATS & MURDER ({len(threats)}) ---")
for k, t in threats[:10]:
    print(f"[{k}] {t}")
