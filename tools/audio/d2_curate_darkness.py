"""Curated translations for The Darkness lines.
Replaces flawed machine translations with authentic, aggressive demonic-serpent Polish dialogue.
"""

import os
import json
import sys

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
from tools.audio.d2_respell import respell_for_tts, serpentize_darkness

CURATED_MAP = {
    # Feeding & Gore
    "Sd00810Darkness": ("At last, I feed!", "Wreszcie nadszedł czas żeru!"),
    "Sd01022DarknessXX": ("Taste their blood!", "Skosztuj ich krwi!"),
    "Sd01030Darkness": ("Feed me their hearts!", "Karm mnie ich sercami!"),
    "Sd01040Darkness": ("Taste their blood!", "Poczuj smak ich krwi!"),
    "Sd01640Darkness": ("Rip out their hearts!", "Wyrwij im serca!"),
    "Sd01640DarknessXX": ("Feed me their hearts!", "Karm mnie ich sercami!"),
    "Sd04050Darkness": ("Tear and mutilate!", "Rozszarpuj i patrosz!"),
    "Sd04870Darkness": ("Yes! Host... feed me their hearts!", "Tak! Nosicielu... karm mnie ich sercami!"),
    "Sd11060Darkness": ("Tear out his heart!", "Wyrwij mu serce!"),
    "Sd11120Darkness": ("Finish him!", "Wykończ go!"),
    "Sd16520Darkness": ("Yessss... rip them to pieces!", "Taaak... rozszarp ich na kawałki!"),
    "Sd16540Darkness": ("Mutilate!", "Patrosz ich!"),
    "Sd16570Darkness": ("Feast on his flesh!", "Żryj jego mięso!"),

    # Taunts, Insults & Host abuse
    "Sd00750Darkness": ("Use my power or die.", "Użyj mojej mocy albo zdechnij!"),
    "Sd00750DarknessXX": ("Hahaha! Use my power or die.", "Hahaha! Użyj mojej mocy albo zdechnij!"),
    "Sd00300Darkness": ("Jackie! Come to the DARK...", "Dżeki! Chodź w ciemność..."),
    "Sd00320Darkness": ("You need me! Let me out! Use my power!", "Potrzebujesz mnie! Wypuść mnie! Użyj mojej mocy!"),
    "Sd00420Darkness": ("Let me out! Come back to the dark, Jackie!", "Wypuść mnie! Wracaj do ciemności, Dżeki!"),
    "Sd00650Darkness": ("You want me, Jackie!", "Pragniesz mnie, Dżeki!"),
    "Sd00770Darkness": ("Let go, Jackie. Let me go!", "Puść kontrolę, Dżeki! Uwolnij mnie!"),
    "Sd01760Darkness": ("NO! The Host will not die...", "NIE! Nosiciel nie może zdechnąć..."),
    "Sd04760Darkness": ("Poor Jackie. You drown in acid regret.", "Biedny Dżeki. Toniesz w kwasie własnych wyrzutów sumienia."),
    "Sd04780Darkness": ("You are alone, Jackie!", "Jesteś zupełnie sam, Dżeki!"),
    "Sd06910Darkness": ("You owe me your life!", "Zawdzięczasz mi życie!"),
    "Sd07820Darkness": ("Fight, host!", "Walcz, nosicielu!"),
    "Sd14450Darkness": ("You dare defy me!", "Śmiesz mi podskakiwać, gnoju?!"),
    "Sd15523x3DarknessXX": ("You are its puppet!!!", "Jesteś tylko marionetką!!!"),
    "Sd15524x2DarknessXX": ("Argh!!! No! Fooooool!", "Argh!!! Nie! Ty tępy chuju!"),
    "Sd15526x3DarknessXX": ("You doom yourself!", "Sam się, kurwa, pakujesz do grobu!"),
    "Sd15770Darkness": ("Accept you are nothing!", "Pogódź się z tym, że jesteś nikim!"),
    "Sd15790Darkness": ("You are a whisper of nothing!", "Jesteś tylko szeptem nicości!"),
    "Sd15800Darkness": ("You are of no consequence!", "Chuja znaczysz!"),
    "Sd15810Darkness": ("You are meaningless!", "Jesteś bez znaczenia!"),
    "Sd15840Darkness": ("You have no soul!", "Nie masz duszy!"),
    "Sd15900Darkness": ("You defy me?!", "Mnie się sprzeciwiasz?!"),
    "Sd16030Darkness": ("You are my puppet...", "Jesteś moją marionetką..."),
    "Sd16600Darkness": ("Foolish host...", "Głupi, tępy nosiciel..."),

    # Jenny & Hell blackmail
    "Sd07690Darkness": ("Kill them all. Or she suffers in Hell... forever.", "Rozjeb ich wszystkich! Albo ta suka będzie smażyć się w Piekle... na wieki!"),
    "Sd07690DarknessXX": ("Her soul is mine. Kill them all. Or she suffers in Hell... forever.", "Jej dusza jest moja! Wyrżnij tych skurwysynów! Albo ona będzie smażyć się w Piekle... na wieki!"),
    "Sd07692DarknessXX": ("Her soul is mine! You will do my bidding!", "Jej dusza należy do mnie! Będziesz spełniać moje rozkazy!"),
    "Sd07800Darkness": ("Resist or she suffers, Jackie!", "Opieraj się dalej, a Dżeni będzie cierpieć, Dżeki!"),
    "Sd07850Darkness": ("She's mine, Jackie. Do my bidding.", "Ona jest moja, Dżeki. Bądź mi posłuszny."),
    "Sd07951DarknessXX": ("Her soul is mine, Jackie. Do my bidding.", "Jej dusza jest moja, Dżeki! Bądź mi posłuszny!"),
    "Sd07980Darkness": ("I will torture her...", "Będę ją torturować..."),
    "Sd08020Darkness": ("Escape. Escape, or you'll burn like Jenny burns...", "Uciekaj! Uciekaj, albo spłoniesz tak jak płonie Dżeni..."),
    "Sd08060Darkness": ("She cries, Jackie. Jenny bleeds because of you!", "Ona płacze, Dżeki! Dżeni krwawi przez ciebie!"),
    "Sd08080Darkness": ("Get out of the light, or Jenny suffers!", "Spierdalaj ze światła, bo Dżeni zapłaci za to mękami!"),
    "Sd13760DarknessXX": ("Reclaim me, Jackie! Or Jenny burns forever!", "Odzyskaj mnie, Dżeki! Albo Dżeni spłonie na zawsze!"),
    "Sd14380Darkness": ("Defy me and Jenny suffers!", "Sprzeciw się, a Dżeni zapłaci za to mękami!"),
    "Sd15529x2DarknessXX": ("Jenny is gone!", "Dżeni przepadła!"),
    "Sd15760Darkness": ("You killed Jenny!", "To ty zabiłeś Dżeni!"),
    "Sd15860Darkness": ("Lose the Darkness and you lose Jenny!", "Strać Ciemność, a stracisz Dżeni na zawsze!"),
    "Sd16670Darkness": ("Jackie!  She burns...", "Dżeki! Ona płonie..."),

    # Cosmic dread & destruction
    "Sd06430Darkness": ("All this delicious suffering!", "Całe to rozkoszne cierpienie!"),
    "Sd07861DarknessXX": ("Kill the light!", "Zgaś to jebane światło!"),
    "Sd10940Darkness": ("Kill them all!", "Rozjeb ich wszystkich!"),
    "Sd15750Darkness": ("Death SURROUNDS you, Jackie.", "Śmierć cię OTACZA, Dżeki!"),
    "Sd15780Darkness": ("Born into chaos, buried in dust!", "Zrodzony w chaosie, pogrzebany w pyle!"),
    "Sd15820Darkness": ("Death wipes you from creation!", "Śmierć wymaże cię z istnienia!"),
    "Sd15850Darkness": ("God is an illusion!", "Bóg jest tylko iluzją!"),
    "Sd16510Darkness": ("Dessstroy!", "Rozpierdol!"),
    "Sd16520Darkness": ("Yessss... rip them to pieces!", "Taaak... rozjeb ich na strzępy!"),
    "Sd16530Darkness": ("Destroy them!", "Zniszcz ich!"),
    "Sd16540Darkness": ("Mutilate!", "Patrosz tych skurwieli!"),
    "Sd16550Darkness": ("Vengeance!", "Krwawa zemsta!"),
    "Sd16570Darkness": ("Feast on his flesh!", "Żryj jego flaki!"),

    # The Siphon
    "Sd07650Darkness": ("Kill them! Bring me the Siphon!", "Zabij ich! Przynieś mi Syfon!"),
    "Sd07680Darkness": ("Resist, Jackie! Bring me the siphon!", "Walcz, Dżeki! Przynieś mi Syfon!"),
    "Sd07860Darkness": ("Bring me the Siphon!", "Przynieś mi Syfon!"),
    "Sd07952DarknessXX": ("Bring me the Siphon! Free Jenny.", "Przynieś mi Syfon! Uwolnij Dżeni!"),
    "Sd08040Darkness": ("Take the Siphon. Make us complete!", "Zabierz Syfon! Dopełnij nas!"),
    "Sd08040DarknessXX": ("Take the Siphon. I need its power to make us complete!", "Zabierz Syfon! Potrzebuję jego potęgi, byśmy stali się jednością!"),
    "Sd14360Darkness": ("Yesssss! Take the Siphon! Give me its power!", "Taaak! Zabierz Syfon! Oddaj mi jego moc!"),
    "Sd16640Darkness": ("Take the Siphon! It will make us complete.", "Weź Syfon! Z nim będziemy niezwyciężeni!"),
}

curated_list = []
for key, (en, pl) in CURATED_MAP.items():
    pl_respelled = respell_for_tts(pl)
    pl_serpent = serpentize_darkness(pl_respelled)
    curated_list.append({
        "key": key,
        "text_en": en,
        "text_pl": pl,
        "text_serpent": pl_serpent
    })

out_path = r"C:\Users\Trilex\Darkness2VR\audio\polish\darkness_curated_lines.json"
with open(out_path, "w", encoding="utf-8") as f:
    json.dump(curated_list, f, indent=2, ensure_ascii=False)

print(f"Saved {len(curated_list)} curated lines to {out_path}")
