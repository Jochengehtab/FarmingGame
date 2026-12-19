# FarmingGame Devlog Studio

Lokaler Desktop-Editor für Gameplay-Devlogs und Promo-Videos. Ein Projekt erzeugt
ein Querformat (1920 × 1080) und ein Hochformat (1080 × 1920), jeweils als MP4
mit 60 Bildern pro Sekunde und geglätteten Kamerafahrten.

## Start unter Windows

1. Python 3.10+ mit Tkinter und FFmpeg mit den Filtern drawtext, libx264 und
   dem concat-Demuxer bereitstellen. Das Studio findet FFmpeg über PATH oder
   als lokale Datei `tools/devlog-studio/bin/ffmpeg.exe` (Windows) bzw.
   `tools/devlog-studio/bin/ffmpeg` (Linux).
2. Im Hauptprojekt den aktuellen Desktop-Build erstellen:

   ```powershell
   cmake --preset windows-native
   cmake --build --preset windows-native
   ```

3. Das Studio starten:

   ```powershell
   py -3 tools/devlog-studio/app.py
   ```

   Alternativ `tools/devlog-studio/start.ps1` ausführen. Unter Linux kann das
   Studio mit `python3 tools/devlog-studio/app.py` gestartet werden, sofern
   Tkinter, FFmpeg und ein aktueller Linux-Spielbuild vorhanden sind.

## Ein Video erstellen

- Das Studio startet mit einer Beispiel-Szenenfolge. Auch `example.json` kann
  geöffnet werden. Über „Spiel-Build“ lässt sich eine andere EXE auswählen.
- Die Git-Stände „Von“ und „Bis“ festlegen (z. B. `3d8697e^` und `HEAD`).
  „Einlesen“ schlägt Szenen anhand lokaler Git-Diffs, Dateipfade und
  Commit-Beschreibungen vor. Die Treffer und nicht zugeordneten Dateien
  stehen im Belegfeld. Der Katalog ist in `studio.py` definiert.
- Vorschläge übernehmen oder Szenen hinzufügen. Texte, Dauer (3–30 Sekunden)
  und Reihenfolge editieren. Die Vorschau wird im Standard-Videoplayer geöffnet.
  Beide Seitenverhältnisse können einzeln angesehen werden.
- Projekt speichern und „Beide Videos exportieren“ wählen. Ein erfolgreicher
  Export speichert den Git-Endstand als Startpunkt für die nächste Ausgabe.

Die Bilder stammen aus dem ausgewählten lokalen Build. Git-Auswahl und
Build-Version sind unabhängig. Bei Bedarf zuerst das Spiel neu bauen.
Die Aufnahmen sind stumm, werden mit der originalen Spielgrafik gerendert
und um eine Titelkarte sowie die eigenen Einblendungen ergänzt.

Der Aufnahmemodus verwendet temporär rohe RGBA-Bilder (etwa 15 GB bei
30 Sekunden pro Szene) und benötigt entsprechenden freien Speicherplatz.
Das Studio bereinigt seine temporären Dateien nach Export oder Abbruch.
Eine Aufnahme kann auch direkt über die Spiel-CLI erfolgen:

```text
FarmingGame --capture-scene swim 1080 1920 300 clip.rgba 60
```

Szenenkennungen: `world`, `camp`, `jump`, `swim`. Das Spiel schreibt
RGBA32-Bilder zeilenweise bei 30 oder 60 fps (Standard: 30). Die CLI
unterstützt Aufnahmen von 3–30 Sekunden.
