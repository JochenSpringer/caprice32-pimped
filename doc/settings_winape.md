# Einstellungsfenster (WinAPE-Stil)

Menü **Options** öffnet ein eigenes Fenster mit den Seiten des WinAPE-Setup-Dialogs:
General, Display, Sound, Memory, Input, Other. Buttons: Help, Save (übernehmen + cap32.cfg schreiben),
Cancel, OK (nur für diese Sitzung übernehmen). ESC = Cancel.

Einstellungen, die Caprice32 nicht kennt, sind **ausgegraut** (Schachbrett-Muster, nicht klickbar).
Einstellungen, die es nur in Caprice32 gibt (CPC-Modell, Video-Plugin, Skalierung, Tastatur-Layout,
Net4CPC, ...), stehen auf der passenden Seite.

## Funktioniert (an Caprice32 angebunden)
- General: CPC-Modell, Plus-Features, Geschwindigkeit, Turbo, Pause bei Fokusverlust
- Display: Grün/Farbe, Helligkeit, Video-Plugin, Skalierung, Seitenverhältnis, Geschwindigkeitsanzeige, Vollbild, Drive-LED
- Sound: Aus/SDL, Samplerate, 8/16 Bit, Mono/Stereo, Lautstärke
- Memory: 64K/128K/320K/576K, ROM-Slots 0-15
- Input: Zeichenmodus + Umlaute, Joystick, CPC-Sprache, PC-Tastaturlayout, Joystick-Emulation
- Other: Drucker (aus / Digiblaster / PDF mit Druckermodell und Papier / Datei), 8-bit (HW mod), Net4CPC, M4 Board, Multiface Two
- Sound: zusätzlich Drucker-Geräusch (Haken "Printer")

## Ausgegraut (WinAPE-Funktion fehlt in Caprice32)
- Profile: Profile selection
- Profile: Save profile
- General / Options: CRTC Type
- General / Options: Plus PPI Emulation
- General / Options: Enable Four Drives (Non-Standard)
- General / Options: Fast Disc Emulation
- General / Options: Save Screenshot on Frame Flyback
- General / Options: Disable Automatic Update
- General / Options: Check for updates now
- General / Timing: Display Every
- Display: Greyscale
- Display / V Hold: V Hold
- Display / Windowed: Half Size Display
- Display / Windowed: Render both lines
- Display / Windowed: Hide Mouse Pointer
- Display / Windowed: Hide Control Panel
- Display / Windowed: Hide Menus
- Display / Windowed: No Right-Click Menu
- Display / Windowed: DirectX Stretch
- Display / Full Screen: Half Size Display
- Display / Full Screen: Render both lines
- Display / Full Screen: Hide Mouse Pointer
- Display / Full Screen: Hide Control Panel
- Display / Full Screen: Hide Menus
- Display / Full Screen: No Right-Click Menu
- Display / Shared: PAL Emulation
- Display / Shared: Linear Palette
- Display / Shared: Show Drive Cylinders
- Display / Full Screen Colours: 8 Bit (Performance)
- Display / Full Screen Colours: 16 Bit (Accuracy)
- Sound / Sound Output: PC Speaker
- Sound / Sound Buffer Synchronisation: slider
- Sound / Other Sounds: Disc Drive Sounds
- Sound / Other Sounds: Tape Loading Sounds
- Sound / Other Sounds: AmDrum
- Memory / RAM: 4M Expansion
- Memory / RAM: 256K Silicon Disc
- Memory / ROMs (expansion slots 0 to 15): Enable 32 ROMs
- Memory / ROMs (expansion slots 0 to 15): Disable all ROMS
- Memory / ROMs (expansion slots 0 to 15): Disable all but Lower, 0 and 7
- Memory / Cartridge: Enable Cartridge
- Memory / Cartridge: file selection (Caprice32: Load / Save menu)
- Input / Key mapping: CPC key mapping (per key, with Joystick)
- Input / With Num Lock On: Key 1 to 3
- Input / With Num Lock Off: Key 1 to 3
- Input: Enable AMX Mouse
- Other / Symbiface II: whole group (Symbiface II is not emulated)
- Other / Printer: Printer
- Other / Printer: Assembler
- Other / Printer: file selection button (the path can be typed)
- Other / Other Devices: Dobbertin SmartWatch ROM Select
- Other / Multiface Two: ROM file selection (file name comes from cap32.cfg: rom_mf2)

## Aufruf (F1)

F1 (oder die Menütaste des Joysticks) öffnet direkt das Einstellungsfenster. Das alte F1-Hauptmenü
entfällt. Sieben Reiter: General, Display, Sound, Memory, Input, Other und **Commands**.
Der Reiter Commands enthält Disk/Tape/Snapshot laden und speichern (Dateidialog des PCs),
Reset, Quit, Memory tool, About und alle Befehle, die früher nur per Funktionstaste
erreichbar waren (mit Angabe der Taste, S+ = Shift). Ein Befehl übernimmt die Einstellungen,
schließt das Fenster und wird dann ausgeführt. Das Fenster wird mit ganzzahliger Skalierung
(2x auf großen Bildschirmen) und ohne Weichzeichnen dargestellt.

## Symbol

`resources/caprice32.ico` wird in cap32.exe eingebettet (cap32.rc, windres). Zur Laufzeit
setzt `appicon_apply()` das Fenstersymbol (SDL), auch unter Linux.

## v4.7.7

- Alle Auswahlfelder (auch die runden) zeigen einen Haken.
- CPC-Modell wählt Firmware und BASIC (Memory > System ROMs). Eigene Dateien dort: Modell zeigt "Customized".
- Pfadfelder sind editierbar (Strg+V / Umschalt+Einfg fügt aus der Zwischenablage ein, Strg+C/X/A).
- Save as... / Load... (unten): Einstellungen unter eigenem Namen im Ordner Settings neben cap32.cfg.
- Display: Bildwiederholrate 50/60 Hz (Link LK4, wirkt nach Reset; wird automatisch ausgelöst).
