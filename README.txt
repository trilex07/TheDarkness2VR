Darkness2VR v0.1.8 (alpha)
========================

Steam VR build: D3D9 proxy + OpenXR for The Darkness II.
Mono cinema screen / projection + VR controller to XInput mapping.

VR settings (menu glowne oraz pauza)
----------------------------------
  Wybierz dodatkowy przycisk "VR settings" prawym spustem, celujac
  kontrolerem. Zakladki: Obraz, Jezyk oraz Sterowanie. Kolko zamyka panel;
  panel przejmuje wejscie do puszczenia przyciskow, aby nie wybrac opcji gry.
  INSERT otwiera ten sam panel z klawiatury.
  NIS: wlacz/wylacz oraz ostrosc 0-100%, zmiana od razu. Procent oznacza
  sile wyostrzania, nie skale rozdzielczosci ani zasieg obszaru spojrzenia.
  Supersampling: 100/125/150% kazdego wymiaru, po restarcie. Niedostepne
  poziomy sa pomijane; 125% to ok. 156% pikseli, 150% to 225%.
  Dubbing polski i tekst polski mozna wlaczac niezaleznie. Zmiana wymaga
  restartu; po zamknieciu gry lokalny pomocnik podmienia zweryfikowane
  archiwa jezyka. Przy ponownym starcie odczekaj zakonczenie tej operacji.
  Nie usuwaj folderu VRSettings: zawiera obie wersje i kopie transakcji.
  Ustawienia sa zapisywane w [VRSettings] aktywnego Darkness2VR.ini.

Tryb leworeczny i zamiana galek (VR settings, Sterowanie)
--------------------------------------------------------
  "Tryb leworeczny" przenosi do lewego kontrolera: glowna bron i jej strzal
  (lewy spust), ciecie macka (L1 + machniecie), przyciski A/B, laser broni
  i menu. Prawy kontroler dostaje chwyt i rzut macka (R1), druga bron,
  celowanie/ADS (prawy spust), X/Y oraz podtrzymanie broni dwurecznej.
  "Zamien galki" osobno: ruch na prawej galce, obrot i kolo broni na lewej.
  Obie opcje sa domyslnie wylaczone i dzialaja od razu po puszczeniu
  przyciskow. Przycisk menu zostaje na lewym kontrolerze, L3+R3 bez zmian.
  Opisy w tym pliku podaja uklad praworeczny. Bron i dlonie to oryginalne
  modele (nie lustrzane): bron w lewym kontrolerze trzyma prawa dlon.

Cele misji (prawy kontroler VR)
------------------------------
  Przytrzymaj kolko (prawy gorny przycisk) przez 1 sekunde, aby pokazac
  tekst celu misji. Przestrzenny znacznik jest ukryty; prowadzi natywna
  fioletowa mgla. Krotkie nacisniecie wykonuje zwykla akcje kolka
  po puszczeniu. W menu kolko nadal dziala od razu jako Wstecz.

Celowanie lewej macki (chwyt)
----------------------------
  Gdy GazeGrab=1 i probka wzroku jest aktualna, cel wybiera spojrzenie.
  Chwyt i rzut korzystaja z tego samego stabilizowanego spojrzenia.
  Krotkie mrugniecie podtrzymuje kierunek do 160 ms od ostatniej poprawnej
  probki; pojedynczy duzy skok pomiaru nie przestawia celu. Nowe spojrzenie
  oddalone o ponad 10 stopni wymaga 20 ms potwierdzenia.
  Bez poprawnego wzroku celuj lewym kontrolerem VR. Promien chwytu jest
  gotowy przed nacisnieciem chwytu; nie wymaga wycelowania glowa.
  Przy utracie obu zrodel mod wraca do natywnego zapytania gry.

Trojkat i wybory
---------------
  Pojedyncze nacisniecie trojkata od razu wysyla natywne Y, takze w rozmowie.
  Dwa krotkie nacisniecia (drugie do 350 ms po puszczeniu pierwszego)
  otwieraja pauze. Pierwsze nacisniecie nadal moze wykonac akcje w grze.
  Podczas rozpoznanego QTE, wyboru egzekucji lub decyzji fabularnej
  szybkie nacisniecia pozostaja natywne; pauza jest na przycisku menu.

VR / kino: awaryjne przelaczanie (CinematicTheater=1, SubmitMode=4)
--------------------------------------------------------------
  Przytrzymaj L3+R3 przez 1,5 sekundy: zwykly VR <-> kino 3D.
  Reczne ustawienie dziala przez 60 sekund, potem automatyka wraca sama.
  Kolejne przytrzymanie przelacza tryb i rozpoczyna nowa minute.
  Pusc oba przyciski przed kolejnym przelaczeniem. Krotkie nacisniecie
  nadal centruje widok i prostuje kat kamery gry w rozgrywce (takze
  na poczatku przytrzymania), zachowujac kierunek obrotu postaci.
  Uzyj tego, gdy kino wlaczy sie podczas zwyklego chodzenia lub rozmowy.
  Po restarcie gry od razu dziala automatyczne wykrywanie cutscenek/video.

Controls & Diagnostics (live hotkeys in game):
---------------------------------------------
  F9  : Cycle Test Pattern (0 = Real Game Capture [default], 1 = Solid Bright Green, 2 = Checkerboard)
  F10 : Cycle Submit Mode (0 = QUAD_LOCAL_HEAD [v0.1.3 cinema], 1 = QUAD_VIEW [view-fixed], 2 = PROJECTION_MONO [v0.1.2 stereo])
  F11 : Cycle Distance (1.5m -> 2.0m -> 2.5m -> 3.0m)

Configuration:
--------------
  %LOCALAPPDATA%\Darkness2VR\Darkness2VR.ini  (or Darkness2VR.ini beside DarknessII.exe)
  [Render]
  TestMode=0      ; 0 = Game capture, 1 = Solid green, 2 = Checkerboard
  SubmitMode=0    ; 0 = QUAD_LOCAL_HEAD (cinema), 1 = QUAD_VIEW, 2 = PROJECTION_MONO
  DistanceM=2.0
  WidthM=2.1
  [Input]
  EnableVRGamepad=1
  RemapPhysicalPorts=1

Install:
--------
1. Make sure SteamVR / PSVR2 App is running.
2. From this folder run:
     powershell -ExecutionPolicy Bypass -File .\build.ps1 -Install
3. Launch "The Darkness II" from Steam normally.

Log:
----
  %LOCALAPPDATA%\Darkness2VR\d3d9.log

Left-handed mode and swapped sticks (VR settings, Controls): two switches, both
off by default, saved as [VRSettings] LeftHanded and SwapSticks. Left-handed mode
puts the main gun, its trigger, the slash (L1 + swing), A/B, the weapon laser and
the menu pointer on the left controller; the grabbing tentacle (R1), second gun,
aim/ADS trigger, X/Y and the two-handed support grip go to the right one. Swap
sticks moves walking to the right stick and turning plus the weapon wheel to the
left. Changes apply as soon as all controls are released. The menu button stays
on the left controller. Hand and gun models are the original ones, not mirrored,
so a right-hand model holds the gun at the left controller. The rest of this file
describes the default right-handed layout.

Mission guidance: hold the upper button on the right controller (Circle) for
one second to show the objective text. The screen-space destination marker is
hidden in the local HUD asset patch; follow the native purple world guidance.
Keep Circle held to maintain the native guidance input; a short tap retains
the unlocked ability. A new press cancels any remaining previous tap pulse.
The native HUD hide is released during guidance and for eight seconds after
the hold, allowing the game's objective panel and guidance to be displayed.
Double Triangle pauses gameplay. Continue restores tracked hands using the
game's pause state, without requiring another double Triangle.

Experimental performance candidate (2026-11-03):
Render/ShaderDemandCache=1 enables indexed, demand-prioritized shader learning
in a separate shader-demand-indexed.bin archive (4096 codes, 4 MiB; startup
inventory remains 2048 one-use objects). Render/ReplayPrepareWorker=1 enables
an experimental same-frame numeric stereo worker. Both default to 0 in the
repository. The prepared test package defaults to Cache only: the worker has
not passed the performance-benefit gate. Neither setting changes resolution.
Use the frozen package Install.ps1 with the game closed; -Mode Cache, Worker,
Both or Off selects an independent profile, and -Restore restores the exact
previous DLL and INI. Restart the game between modes. FPS gains are unverified.
SMAA trial (2026-11-04): [Render] SMAA=1 enables SMAA 1x HIGH after NIS.
Default OFF. It filters detected edges at the existing eye resolution, with no
temporal history/jitter or guessed depth/motion. It may soften thin details;
it does not guarantee removal of temporal shimmer. FXAA can stay disabled.
Diagnostics/SmaaExperiment=1 enables the same path for the isolated candidate
without changing the accepted main INI. Restart after changing either setting.
Both current eyes fall back together if filtering is unavailable. Cached D3D11
commands retain independent current inputs; no CPU image readback or per-frame
command recording. Do not combine this trial with the rejected DLAA experiment.
NIS tracking fallback: Render/FoveaCenterFallback=1 (default) keeps the
sharpening area at the fixed image center when an eye gaze is unavailable.
This prevents switching to full-image NisSharpness during blinks. Value0
restores the legacy uniform fallback. Resolution and NIS strength are unchanged.

Menu/input candidate (2026-11-04): title and front-end options stay on the
cinema screen, without a second gameplay HUD contraction. Pause, options and
talent menus receive 1.55x gameplay UI scale. Pause hides first-person hands,
guns and tentacles while preserving the world and menu. Hold R3 to open the
larger weapon wheel in front of the eyes; move the opening hand to select and
release R3 to equip. The wheel follows head position and orientation. Native
shotgun fire ownership selects the shotgun icon. Left demon grip/held actions
suppress synthetic weapon-switch shortcuts until 250ms after release; native
X actions remain available. The accompanying DLC script repair hides only
yellow destination arrows, retaining objective text and purple world guidance.
With WeaponWheel enabled, legacy empty-hand trigger and double-X weapon-switch
shortcuts are disabled. Select single/dual/two-handed loadouts through the
wheel; ordinary trigger fire and native X interactions still pass through.

Two-handed aiming: equip a two-handed firearm in the wheel, put the left
controller in front of the right hand and squeeze the left grip near the
fore-end (within 50cm to engage). Both hands steer the gun and actual shot.
Supported fire uses half the native spread cone; release the grip to return
to right-hand aim. Crossed/untracked hands fall back safely. Dual-wielded guns
remain independently aimed. This changes accuracy, not native recoil animation.
The VR Settings entry/panel follows the current native menu and its laser
surface. Verified light-map specular materials use the actual per-eye camera
origin, with native material constants restored after each draw.
