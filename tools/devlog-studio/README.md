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

- Unter „Shorts & Musik“ kannst du den Video-Stil wählen. Ein neues Projekt
  nutzt den Social-Stil: 14 Sekunden Gameplay, Hook ab dem ersten Bild,
  Spielname, kurze Szenentexte und eine Abschlussfrage. Der klassische Stil
  behält die Titelkarte. Beide Formate werden in 60 FPS exportiert.
- „Hook-Idee“ erzeugt einen bearbeitbaren Einstieg passend zur ersten Szene.
  „Post-Text kopieren“ kopiert den Spielnamen, die Szenentexte und passende
  Hashtags zur manuellen Veröffentlichung.
- Wähle Cozy, Adventure oder Chiptune, um automatisch eine eigene
  instrumentale Tonspur zu erzeugen. „Neue Melodie“ ändert den Seed und
  „Musik anhören“ öffnet eine WAV-Vorschau. Der Seed wird im Projekt gespeichert,
  die gleiche Tonspur läuft in beiden Videos. „Keine Musik“ exportiert stumm.
- Unter „Szenen & Git“ die Git-Stände „Von“ und „Bis“ festlegen (z. B.
  `3d8697e^` und `HEAD`). „Einlesen“ schlägt Szenen anhand lokaler Git-Diffs,
  Dateipfade und Commit-Beschreibungen vor. Treffer und nicht zugeordnete
  Dateien stehen im Belegfeld. Der Katalog ist in `studio.py` definiert.
- Vorschläge übernehmen oder Szenen hinzufügen. Texte, Dauer (3–30 Sekunden)
  und Reihenfolge editieren. Die Vorschau enthält Schriftzüge und Musik
  passend zur Position der Szene im Video. Beide Seitenverhältnisse können
  einzeln angesehen werden.
- Projekt speichern und „Beide Videos exportieren“ wählen. Ein erfolgreicher
  Export speichert den Git-Endstand als Startpunkt für die nächste Ausgabe.

Die Bilder stammen aus dem ausgewählten lokalen Build. Git-Auswahl und
Build-Version sind unabhängig. Bei Bedarf zuerst das Spiel neu bauen.
`example.json` enthält eine fertige Social-Short-Vorlage. Ältere Projekte
öffnen sich mit dem klassischen Stil und ohne Musik.

## Rezept für Shorts, TikTok und Reels

Als Startpunkt für FarmingGame eignen sich 12–20 Sekunden mit einem
sichtbaren Gameplay-Moment im ersten Bild. Dann folgt ein konkretes Detail
oder eine Mini-Geschichte, abgeschlossen mit einer kurzen Frage oder einem
Aufruf. Teste unterschiedliche Einstiege und Längen mit deiner Zielgruppe.

- YouTube bewertet unter anderem, ob ein Short angesehen oder weggewischt
  wird, wie lange Zuschauer bleiben und ob sie das Video mögen. Der Einstieg
  sollte unmittelbar zeigen, warum sich das Anschauen lohnt.
  [YouTube Shorts – Empfehlungen](https://support.google.com/youtube/answer/11914225/)
  und [YouTube – Gespräch zum Einstieg](https://blog.youtube/creator-and-artist-stories/youtube-shorts-deep-dive/).
- TikTok berücksichtigt insbesondere vollständige Wiedergaben, Überspringen,
  Interaktionen und Wiedergabezeit. Die Struktur aus Einstieg, Hauptteil und
  Abschluss sowie lesbare Texte und Audio sind Ausgangspunkte aus den
  Empfehlungen für Werbeclips.
  [TikTok – Empfehlungen](https://support.tiktok.com/en/using-tiktok/exploring-videos/how-tiktok-recommends-content)
  und [TikTok – Creative Best Practices](https://ads.tiktok.com/resources/help/article/creative-best-practices).
- Für Instagram liefert der 9:16-Export eigene Inhalte mit Schriftzügen im
  oberen mittleren Bildbereich, frei von den üblichen unteren und rechten
  Bedienelementen. Trial Reels ermöglichen Tests mit Nicht-Followern.
  [Meta – Reels-Videoanzeigen](https://secure.facebook.com/business/ads/facebook-instagram-reels-ads/)
  und [Meta – Trial Reels](https://about.fb.com/news/2024/12/trial-reels-try-content-non-followers-first-see-what-perfoms-best/).
- Bei Indie-Spielen sollten Clips ohne vorheriges Wissen verständlich sein
  und das Spiel namentlich erkennbar machen.
  [How To Market A Game – Indie-Game-Fallstudie](https://howtomarketagame.com/2022/02/07/seven-great-tips-for-marketing-your-indie-game-on-tiktok/).

### Musik

Die Tonspur entsteht aus prozedural erzeugten Noten, synthetischen
Instrumenten und Schlagzeugwellen, ohne importierte Songs, Aufnahmen oder
Samples. Stil und Seed stehen im Projekt und in den MP4-Metadaten. Das
vermeidet die üblichen Abhängigkeiten von Plattform-Musikkatalogen, die für
kommerzielle Nutzung und plattformübergreifende Veröffentlichung
eingeschränkt sein können. Automatisierte Urheberrechts-Claims lassen sich
damit nicht mit Sicherheit ausschließen.
[GEMA – Musik auf TikTok](https://www.gema.de/en/w/help/users/use-music/social-media-websites/tiktoks-non-commercial-and-commercial)
und [YouTube – Content-ID-Claims](https://support.google.com/youtube/answer/6013276).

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

Die Studio-Tests lassen sich mit `python3 tools/devlog-studio/test_studio.py`
(Windows: `py -3 tools/devlog-studio/test_studio.py`) ausführen.
