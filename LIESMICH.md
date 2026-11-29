# Caprice32 (pimped) – Caprice32 mit WinApe-Erweiterungen

Fork von [Caprice32](https://github.com/ColinPitrat/caprice32) (Amstrad-CPC-Emulator für Linux, Windows und macOS)
mit den Erweiterungen aus dem WinApe-Projekt:

- PDF-Drucker-Emulation (Druckerengine „pe“, mehrere Druckermodelle, Papierarten) – `doc/printer_pdf.md`
- Einstellungsfenster im WinApe-Stil (Seiten General, Display, Sound, Memory, Input, Other) – `doc/settings_winape.md`
- Zeichenmodus der PC-Tastatur mit Umlauten (ä ö ü ß) – `doc/charmode.md`
- M4-Board (SD-Ordner, Netz, HTTP) – `doc/m4.md`
- Drucker- und Laufwerksgeräusch, 8-Bit-Druckerumbau, Graustufen-Monitor, Datei-Dialog des Betriebssystems

Jede Erweiterung ist ein eigener Commit auf `master` und lässt sich so in der Historie nachvollziehen.

## Download

Fertige Pakete unter **Releases** (rechts auf der Repository-Seite):

- `caprice32-pimped-<version>-linux-x86_64.tar.gz` – Linux 64 Bit
- `caprice32-pimped-<version>-windows-x64.zip` – Windows 64 Bit
- `caprice32-pimped-<version>-macos-<arch>.tar.gz` – macOS (Apple Silicon und Intel)
- `caprice32-pimped-<version>-openbsd-<arch>.tar.gz` – OpenBSD

Zwischenstände: Reiter **Actions** › Lauf „Pakete (pimped)“ anklicken › unten bei *Artifacts* herunterladen.

## Installieren und starten (Linux)

```bash
sudo apt install libsdl2-2.0-0 libfreetype6 libpng16-16 zlib1g     # einmalig (Debian/Ubuntu/Mint)
tar xzf caprice32-pimped-*-linux-x86_64.tar.gz
cd caprice32-pimped-*/
./cap32                       # Menü und Einstellungen: F1
./install-desktop.sh          # optional: Eintrag mit Symbol im Startmenü
```

Alles liegt im Programmordner: `cap32.cfg`, `rom/`, `m4sd/` (M4-„SD-Karte“), PDF-Ausgabe.
Der Ordner lässt sich verschieben (danach `install-desktop.sh` erneut ausführen). Für M4: `M4ROM.BIN` nach `rom/` legen.
CPC-ROMs liegen bei; Original-Firmware-Dateien (z. B. OS6128.ROM) lassen sich dort austauschen.

## Installieren und starten (Windows)

1. `caprice32-pimped-…-windows-x64.zip` herunterladen und in einen eigenen Ordner entpacken, z. B. `C:\CPC\cap32`.
   Nicht aus dem ZIP heraus starten.
2. `cap32.exe` starten. Alle nötigen DLLs liegen dabei. Menü und Einstellungen: F1.
3. Windows SmartScreen meldet bei unbekannten Programmen „Der Computer wurde durch Windows geschützt“:
   *Weitere Informationen › Trotzdem ausführen*.

Auch hier liegt alles im Programmordner (`cap32.cfg`, `rom\`, `m4sd\`, PDF-Ausgabe).

## Neue Version veröffentlichen

1. Bei Bedarf die Versionsnummer in `src/cap32.h` (`VERSION_STRING`) erhöhen und committen.
2. Tag setzen und pushen, z. B.:
   ```bash
   git tag pimped-v4.7.5
   git push origin pimped-v4.7.5
   ```
3. Der Workflow „Pakete (pimped)“ baut Linux und Windows und legt unter *Releases* das Release
   „Caprice32 (pimped) v4.7.5“ mit beiden Paketen und Prüfsummen an.

Tags ohne `pimped-` (z. B. `v4.7.5` oder `latest`) gehören zu den Workflows des Originals und erzeugen keine
pimped-Pakete.

## Selbst bauen

Linux (Debian/Ubuntu/Mint):
```bash
sudo apt install build-essential pkg-config libsdl2-dev libfreetype6-dev zlib1g-dev libpng-dev
bash packaging/build-linux.sh      # -> out/caprice32-pimped-<version>-linux-<arch>.tar.gz
```

Windows: [MSYS2](https://www.msys2.org) installieren, die **MINGW64-Shell** öffnen, die Pakete aus dem Kopf von
`packaging/build-windows.sh` mit `pacman -S --needed …` installieren, dann `bash packaging/build-windows.sh`.

macOS: `bash packaging/build-macos.sh`, OpenBSD: `sh packaging/build-openbsd.sh` (Voraussetzungen jeweils im Kopf des Skripts).

## Neuerungen aus dem Original übernehmen

```bash
git remote add upstream https://github.com/ColinPitrat/caprice32.git   # einmalig
git fetch upstream
git merge upstream/master
git push origin master
```
Konflikte zeigt git dabei Datei für Datei an.

## Fehlersuche

| Meldung | Ursache / Lösung |
|---|---|
| `Package sdl2 was not found` | `libsdl2-dev` fehlt (nur beim Selbstbauen) |
| Start: `error while loading shared libraries: libSDL2…` | Laufzeitpakete aus „Installieren“ nachinstallieren |
| Kein Ton / kein Druckergeräusch | `SDL_AUDIODRIVER=pulseaudio ./cap32` bzw. `pipewire` versuchen |
| Windows: `zlib.h` / `SDL.h` nicht gefunden | Build nicht in der MSYS2-**MINGW64**-Shell gestartet (die „MSYS“-Shell reicht nicht) |
| „Linux build“ auf `master` rot beim Schritt *update-tag* | Workflow des Originals darf das Tag `latest` nicht setzen; Bauen und Tests sind davon nicht betroffen |
