# Pixel Art MCP – Projektplan

Ein KI-Agent soll eine eigene Figur direkt auf dem Pixelraster zeichnen, das Ergebnis prüfen und einzelne Teile korrigieren können. Aus derselben Arbeit entstehen drei Produkte für unterschiedliche Zwecke.

| Ergebnis | Verwendung |
| --- | --- |
| Editierbares Projekt mit vollständiger Zeichenhistorie | Arbeit fortsetzen, Entscheidungen nachvollziehen und Varianten erstellen |
| Sprite-Paket mit transparenten PNGs, Animationen und Metadaten | Eigene Figuren einzeln oder als zusammengehöriges Set anbieten |
| Wiedergabe des Zeichenprozesses | Making-of als Bildfolge oder Video veröffentlichen |

**Erster Meilenstein:** Ein Agent zeichnet eine neue 32×32-Gärtnerin mit Strohhut und rotem Halstuch. Er korrigiert die Hutkrempe nach der Vorschau, schließt das Projekt und öffnet es erneut. Aus der Aufzeichnung entstehen ein identisches Endbild und eine Bildfolge, in der auch die Korrektur sichtbar ist.

## So arbeitet der Agent

1. **Anlegen.** Der Agent wählt Raster, Palette, Fußpunkt und eine erste Pose. Der Server liefert die IDs für Projekt, Frame und Ebene sowie die aktuelle Revision. Der Ursprung liegt links oben, X wächst nach rechts, Y nach unten.
2. **Zeichnen.** Der Agent setzt Koordinaten und Farben direkt. Er bündelt zusammengehörige Striche, etwa „Hutkrempe und Schatten“, in einem Aufruf. Python zeichnet ganzzahlig ohne Kantenglättung und exportiert die Bilder. Bildgeneratoren sind ausgeschlossen.
3. **Prüfen.** Der Agent sieht die Figur in Originalgröße und vergrößert. Für kleine Korrekturen liest er nur einen Ausschnitt als Raster mit Farblegende. Die Antwort nennt belegte Grenzen, Farben, auffällige Einzelpixel und Abweichungen vom Fußpunkt.
4. **Korrigieren.** Der Agent ändert gezielt eine Ebene oder nimmt einen ganzen Arbeitsschritt zurück. Er kann den Zwischenstand „Grundfigur“ markieren und später als Ausgangspunkt für Varianten verwenden.
5. **Animieren.** Der Agent dupliziert die Ausgangspose, bearbeitet die bewegten Körperteile und prüft die Schleife mit halbtransparentem Nachbarframe und festem Fußpunkt.
6. **Ausgeben.** Der Nutzer wählt eine Revision für den Verkauf und einen Abschnitt der Historie für das Making-of. Beide lassen sich später erneut exportieren.

## MCP-Schnittstelle

Lokaler Python-Server über `stdio`. Die Werkzeuge verwenden JSON-Schemas, liefern kleine strukturierte Antworten und geben Bilder auf Wunsch mit zurück. Die Protokollanbindung bleibt vom Zeichenkern getrennt. Grundlagen sind das [offizielle Python-SDK](https://github.com/modelcontextprotocol/python-sdk) und die [MCP-Werkzeugspezifikation](https://modelcontextprotocol.io/specification/2025-11-25/server/tools).

| Werkzeug | Aufgabe |
| --- | --- |
| `project_open` | Projekt anlegen oder laden, Raster, Palette, Ebenen, Frames und Revision abrufen |
| `draw_batch` | Geordnete Liste aus Pixeln, Linienzügen, gefüllten Polygonen, Rasterausschnitten und Radierer anwenden |
| `inspect` | Ausschnitt, Raster, Vorschau, Vergleich zweier Revisionen oder Prüfbericht abrufen |
| `history_list` | Schritte nach Revision, Frame oder Kapitel filtern und seitenweise lesen |
| `history_edit` | Kapitel setzen, Änderung rückgängig machen, wiederholen oder früheren Stand als Variante öffnen |
| `export` | Bestimmte Revision als PNG, Atlas, Verkaufspaket oder Replay ausgeben |
| `animation_edit` | Ab der Animationsphase Frames kopieren, ordnen und Laufzeit, Richtung sowie Anker setzen |

**Beispiel für einen Aufruf von `draw_batch`** im angelegten Projekt mit zwei benannten Farben

```json
{
  "project": "gaertnerin",
  "frame": "idle_front",
  "layer": "hut",
  "expected_revision": 7,
  "request_id": "hut-008",
  "label": "Krempe nach rechts verlängern und Lichtkante setzen",
  "operations": [
    {"op": "line", "color": "straw", "points": [[18, 9], [22, 9], [23, 10]]},
    {"op": "pixel", "color": "strawLight", "at": [21, 9]}
  ]
}
```

Bei Erfolg erhält der Agent Revision 8, die geänderte Fläche und die Anzahl tatsächlich veränderter Pixel. Liegt ein Punkt außerhalb des Rasters oder fehlt eine Farbe, nennt die Antwort Operationsindex, Problem und zulässige Werte. Der gesamte Aufruf bleibt dann ohne Wirkung. Bewusst abgesetzte Pixel wie Funken erzeugen nur einen Hinweis.

## Aufzeichnung und Wiederherstellung

Die Aufnahme beginnt beim Anlegen des Projekts. Jede gespeicherte Revision entspricht einem bestätigten Bearbeitungsschritt. Innerhalb des Schritts bleibt die Reihenfolge aller Zeichenoperationen erhalten. Dadurch kann der Agent viele Striche auf einmal senden und das Video sie einzeln zeigen.

- **Ausgangszustand.** Rastergröße, Farbschlüssel mit RGBA-Werten, Transparenz, Ebenenreihenfolge, Frames, Anker und Formatversion speichern. Importierte Vorlagen mit ihren tatsächlichen Pixeln als Startzustand einbetten. Bei einem fertigen PNG beginnt die nachvollziehbare Historie mit dem Import.
- **Pro Schritt.** Fortlaufende Revision, UTC-Zeitpunkt, Sitzung, Akteur, kurze Beschriftung, Ziel und ursprüngliche Befehle speichern. Pro Operation die betroffenen Pixel vor und nach der Änderung festhalten. Änderungen an Palette, Ebenen, Ankern und Animationen ebenso erfassen. So bleibt die Wiedergabe auch nach Änderungen am Zeichenalgorithmus pixelgenau.
- **Speicherung.** Eine lokale SQLite-Datei pro Projekt. Historie, aktuelle Revision und Ergebnis einer Anfrage gemeinsam in einer Transaktion sichern. Eine identische Wiederholung derselben Anfrage liefert das gespeicherte Ergebnis. Dieselbe Anfrage-ID mit anderem Inhalt oder eine veraltete Revision erzeugt einen Konflikt. Der Agent liest die Änderungen und setzt auf dem aktuellen Stand fort.
- **Korrekturen.** Undo und Redo hängen Gegenoperationen beziehungsweise Wiederholungen mit Verweis auf den ursprünglichen Schritt an. Eine neue Bearbeitung nach Undo beendet die Redo-Kette. Varianten erhalten eine eigene Projektdatei mit einer Kopie der Historie bis zur gewählten Revision und einem Verweis auf ihren Ursprung.
- **Langzeitnutzung.** Regelmäßige Zwischenstände beschleunigen das Springen. Ein vollständiger Replay ab dem Startzustand muss unabhängig davon funktionieren. Eine versionierte JSONL-Ausgabe macht die Historie auch außerhalb des Servers lesbar. Aufgezeichnet werden Bearbeitungen und bewusst gesetzte Kommentare. Chatverläufe und Zugangsdaten gehören nicht ins Projekt.

## Vom Zeichenprozess zum Video

Die **Zeichenhistorie** zeigt, wie die Figur entstanden ist. Die **Spielanimation** beschreibt, wie sie sich im fertigen Zustand bewegt. Beide haben eigene Zeitachsen. Für einen Clip kann am Ende des Zeichenprozesses die fertige Laufanimation abgespielt werden.

| Modus | Wiedergabe |
| --- | --- |
| Protokoll | Alle Schritte samt Korrekturen in Reihenfolge, mit den gemessenen Abständen zwischen Aufrufen |
| Zeitraffer | Leerlauf kürzen, Operationen auf eine Zieldauer verteilen und Kapitel kurz stehen lassen |
| Schnitt | Ausgewählte Kapitel oder Frames zeigen, mit optionalen Beschriftungen, Raster und abschließender Animationsschleife |

Innerhalb eines Sammelaufrufs kennt der Server die Reihenfolge. Die Anzeigedauer einzelner Striche legt das Replay fest. Wird ein ganzer Rasterausschnitt eingesetzt, erscheint er als ein Schritt. Für ein detailliertes Making-of zeichnet der Agent Kontur, Grundfarben, Schatten, Licht und Korrekturen als getrennte Operationen.

**Beispiel für einen 30-Sekunden-Clip** bei 30 Bildern pro Sekunde

| Zeit | Inhalt |
| --- | --- |
| 0–5 s | Silhouette und Fußpunkt |
| 5–13 s | Kleidung, Gesicht und Strohhut |
| 13–21 s | Schatten, Lichtkanten und sichtbare Korrektur der Krempe |
| 21–26 s | Fertige Figur in zwei Vergrößerungen |
| 26–30 s | Laufanimation in Schleife |

Zuerst nummerierte PNGs und eine Schnittliste mit Revisionen, Zeiten und Bildrate exportieren. Später lokal per FFmpeg zu MP4 kodieren. Für Hochformat (1080×1920) und Querformat (1920×1080) das Raster ganzzahlig mit Nearest Neighbor skalieren und zentrieren. Hintergrund und Beschriftungen bleiben Teil der Videodarstellung. Die transparenten Verkaufsbilder werden separat gerendert.

## Passend zu FarmingGame

Der allgemeine Editor unterstützt frei wählbare Raster und Paletten. Optionale Profile legen die Maße und die Reihenfolge der Frames für das Spiel fest.

| Profil | Vorgaben |
| --- | --- |
| Land | 64×64, Anker (32, 56). Fünf Richtungen von vorn über links nach hinten. Pro Reihe eine Ruhepose, sechs Geh- und sechs Angriffsframes. Sechste Reihe für optionale Drehangriffe in Spalten 7–12, ab null gezählt. Rechte Richtungen werden im Spiel gespiegelt. |
| Schwimmen | 32×32, Wasserlinie bei Y=28. Fünf Richtungen mit je einer Ruhepose und sechs Schwimmframes. |
| Freie Figur | Zum Einstieg 32×32, eigene Palette und beliebig viele Posen. Auch einzeln als PNG nutzbar. |

Für Linien und Flächen dient [Drawing](../tools/draw_building_sprites.py) als Vorlage, für benannte Farben die [Einheitenpalette](../tools/draw_unit_sprites.py) und für Rasterprüfung und PNG-Ausgabe das [Figurenskript](../tools/draw_character_sprites.py). Passende Routinen über einen optionalen lokalen Adapter wiederverwenden. Der eigenständige Kern muss auch in einem leeren Verzeichnis funktionieren.

Das Landprofil gegen [Atlas-Importer](../tools/import_sprite_sheets.py) und [Spielrenderer](../src/engine/view/sprite_sequence.h) prüfen, das Schwimmprofil gegen [Schwimmexport](../tools/draw_swim_sprites.py) und [Wasserlinie](../src/engine/view/swim_sprites.h). Ein unvollständiges Set darf als Vorschau ausgegeben werden. Für den Spielatlas muss der Export fehlende Pflichtposen mit Richtung und Spalte melden.

## Eigenständige Vermarktung

Für die erste Serie eine eigene Figur auf leerem Raster entwickeln. Ein freigegebenes Stilprofil hält Farbwerte, Konturbreite, Proportionen und Lichtquelle für weitere Figuren fest. Vorhandene Spielgrafiken dienen zur Prüfung von Maßen und Abläufen. Bei übernommenen Bestandteilen die Quelle, erlaubte Verwendung und den Freigabestatus je Bestandteil dokumentieren.

Pro veröffentlichter Version ein ZIP mit transparenten Einzelbildern, Sprite-Sheet, `manifest.json` mit Frame-Rechtecken, Ankern, Abspieldauer und Richtungen, einer Vorschaugrafik sowie dem vom Anbieter gewählten Lizenztext erzeugen. Das Paket erhält eine eigene Versionsnummer und die verwendete Projektrevision. Bei ungeklärten Bestandteilen oder fehlendem Lizenztext bleibt der Export ein Entwurf. Die Arbeitsdatei, interne Historie und Videoquellen bleiben privat und lassen sich gezielt separat exportieren.

## Umsetzung im Unterprojekt

Geplant sind ein eigenes `pyproject.toml`, ein Python-Paket unter `src/pixel_art_mcp/` und eigene Tests unter `tests/`. Der lokale Server benötigt weder SDL noch einen laufenden Spielprozess. Der Nutzer legt das Arbeitsverzeichnis fest. Exporte gehen in einen eigenen Ausgabeordner mit Projekt und Revision im Pfad. Der Spiel-Build bleibt unabhängig.

| Phase | Lieferumfang | Abnahme |
| --- | --- | --- |
| 1 · Erste Figur | Rasterkern, Palette, Ebenen, MCP-Aufrufe, Vorschau, SQLite-Historie, Undo/Redo, PNG und einfache Wiedergabe als Bildfolge | Die Gärtnerin lässt sich über einen MCP-Client zeichnen. Nach Neustart stimmen alle RGBA-Pixel der letzten Wiedergabe mit dem PNG überein. Fehlerhafte, wiederholte und konkurrierende Aufrufe erzeugen keine doppelten oder halben Schritte. |
| 2 · Animation | Frames, Nachbaransicht, Schleife, Ankerprüfung und beide Spielprofile | Eine Gehsequenz läuft ohne unbeabsichtigtes Verrutschen. Testatlanten haben die erwarteten Zellen und Richtungen. |
| 3 · Veröffentlichung | Varianten, Herkunftsangaben, Paketexport und Vorschauen | Ein entpacktes Set lässt sich allein mit PNG und Manifest korrekt abspielen. Der Paketinhalt enthält ausschließlich freigegebene Dateien. |
| 4 · Video | Kapitel, Schnittliste, Hoch- und Querformat, optionaler MP4-Export | Der Beispielclip hat 900 Bilder. Derselbe Schnitt lässt sich nach einem Neustart aus der Historie erneut als identische PNG-Folge ausgeben. |

## Installation und Benutzung

Der lokale Server ist implementiert. Er verwendet Python ab 3.11, Pillow, das MCP Python SDK und SQLite. Für MP4 wird FFmpeg verwendet. Die optionale Python-Abhängigkeit `imageio-ffmpeg` liefert eine FFmpeg-Binärdatei, wenn im System keine vorhanden ist.

Im Ordner `pixel-art-mcp` mit [uv](https://docs.astral.sh/uv/) installieren und testen.

```sh
uv sync --extra video
uv run python -m unittest discover -s tests -v
```

Den MCP-Server lokal über Standard-Ein- und -Ausgabe starten. Der Client übernimmt normalerweise den Start.

```sh
uv run --extra video pixel-art-mcp --workspace workspace
```

### MCP-Client konfigurieren

Codex kann den MCP-Server dauerhaft aus seiner globalen Konfiguration starten. Im Unterprojekt genügt einmalig der folgende Aufruf. Unter WSL erkennt das Skript zusätzlich eine installierte native Windows-Codex-CLI und trägt dort einen Start über dieselbe WSL-Distribution ein. Beide verwenden das gleiche Arbeitsverzeichnis.

```sh
uv run --locked --extra video python scripts/connect_codex.py
codex mcp list
```

Der Eintrag `pixel-art` bleibt über Codex-Neustarts hinweg aktiv. Bei jedem Serverstart stellt `uv run --locked --extra video` die im Lockfile festgelegte Python-Umgebung bereit. Neue Codex-Sitzungen entdecken die Werkzeuge automatisch. Das Skript kann nach einem Umzug des Projektordners erneut ausgeführt werden.

Für andere MCP-Clients lässt sich der registrierte Startbefehl aus `codex mcp get pixel-art --json` übernehmen.

### Beispielprojekt und Arbeitsweise

Der vollständige Beispielablauf benutzt einen echten MCP-Client und zeichnet die Gärtnerin mit expliziten Polygonen, Linien und Pixeln. Er legt eine SQLite-Datei an und exportiert das Endbild, den Atlas, die History, ein Entwurfspaket und ein 30-Sekunden-MP4 mit 900 Bildern. Für weitere Durchläufe jeweils einen neuen Projektnamen wählen.

```sh
uv run --extra video python examples/gardener.py --workspace workspace --project gardener-v2
```

Ein Agent kann anschließend eine vorhandene Figur mit `project_open` öffnen, ihre aktuelle Revision lesen und weitere beschriftete Zeichenoperationen ausführen. `project_edit` ergänzt Ebenen, Paletten, Stil und Herkunftsangaben. `animation_edit` erzeugt Kopien von Posen und setzt die Reihenfolge. `inspect` liefert dazu Raster, Bildvorschau, Vergleich, Onion-Skin oder Kontaktbogen. `export` mit `kind=gif` gibt eine abspielbare Animationsschleife aus.

### Animationen

Eine Figur kann mehrere benannte Animationen besitzen, beispielsweise `idle`, `walk`, `attack` und `wave`. Jeder Schritt referenziert einen vorhandenen Frame und kann dessen normale Abspieldauer überschreiben. Die Modi `loop`, `once` und `pingpong` bestimmen die Wiedergabe. Bei Pingpong werden die inneren Schritte rückwärts wiederholt, ohne die beiden Endposen doppelt anzuzeigen. Der Anker bleibt bei der Vorschau und den animierten Exporten an der gleichen Stelle. Spielatlanten behalten die ursprünglichen Zellanker.

Der Agent kann mit `animation_batch` bis zu 64 Posen in einer Transaktion erstellen oder bearbeiten. Jeder Eintrag besitzt `name`, optional `copy_from`, `anchor`, `row`, `column`, `duration_ms` und eine Liste `drawings` mit jeweils `layer` und `operations`. Zum Korrigieren einer vorhandenen Pose setzt der Agent `create=false`. Die Zeichenoperation `erase_rect` leert ein Rechteck. `translate` verschiebt die nichttransparenten Pixel aus einem Rechteck `[x,y,width,height]` um einen ganzzahligen Versatz `[dx,dy]` und leert deren Ausgangspositionen. Die Reihenfolge und die Pixeländerungen aller Posen werden in der Historie gespeichert.

Beispiel für eine benannte Gehschleife im Projekt mit den vorhandenen Frames `walk_01` und `walk_02`.

```json
{
  "project": "animated-farmer",
  "expected_revision": 10,
  "request_id": "walk-timeline",
  "action": "clip_set",
  "name": "walk",
  "playback": "loop",
  "steps": [
    {"frame": "walk_01", "duration_ms": 100},
    {"frame": "walk_02", "duration_ms": 120}
  ]
}
```

In `animation_edit` setzt `clip_set` die Reihenfolge und Zeiten, `clip_remove` entfernt eine Animation und `frame_remove` entfernt ungenutzte Posen. Alle Änderungen sind über Undo und Redo nachvollziehbar.

Mit `inspect`, `mode="animation"` und `clip="walk"` prüft der Agent die Posen im Kontaktbogen, einschließlich Fußpunkt, Dauer, Grenzen relativ zum Anker und Anzahl der Änderungen zwischen benachbarten Posen. Lange Abläufe lassen sich mit `preview_offset` seitenweise ansehen.

| Export | Animation |
| --- | --- |
| `gif` | Animierte Vorschau, Dauer auf 10-ms-Schritte gerundet |
| `apng` | Transparente, animierte PNG mit RGBA-Pixeln und Millisekunden-Timing |
| `atlas` | Sprite-Sheet mit Frame-Rechtecken, Ankern und benannten Abläufen in der Manifest-Datei |
| `package` | Einzelbilder, Sheet, Metadaten und Lizenz im ZIP |
| `mp4` | Aufzeichnung der gezeichneten Posen und optional ein abschließender Animationsclip |

Der Parameter `clip` wählt eine einzelne Animation für GIF, APNG, Atlas oder Paket aus. Ohne `clip` enthält der Atlas bzw. das Paket alle Frames und Abläufe. Beim Making-of folgt `follow_frames=true` der jeweils bearbeiteten Pose. Mit `clip` und `animation_seconds` wird die fertige Bewegung am Ende abgespielt.

Das Animationsbeispiel zeichnet eine originale Figur mit 13 handgezeichneten Posen auf getrennten Ebenen. Es erzeugt Ruhe-, Geh- und Winkanimationen, exportiert GIFs, APNGs, Atlanten, ein gemeinsames ZIP, die Historie als JSONL und ein Making-of-Video. Der Namensparameter ermöglicht wiederholte Durchläufe.

```sh
uv run --locked --extra video python examples/animated_farmer.py --workspace workspace --project animated-farmer-v2
```

Für einen transparenten Verkaufsexport `kind=package`, `version` und den gewünschten `license_text` angeben. Eingefügte PNGs im Unterordner `workspace/imports` müssen die Canvasgröße haben. Der Import wird als eigener Historieneintrag erfasst. Herkunftsangaben lassen sich mit `origin_update` vervollständigen. Die Beispielserie erzeugt ein Entwurfspaket, da noch keine Lizenz für den Verkauf festgelegt wurde.

### Historie und Video in der Praxis

Eine Arbeitsdatei liegt unter `workspace/<projekt>.sqlite3`. Zu jeder Revision speichert der Server einen vollständigen Zwischenstand. Bei Zeichenoperationen enthält die Historie zusätzlich die einzelnen Pixeländerungen. Die Wiedergabe rekonstruiert diese Änderungen in Reihenfolge und prüft das Ergebnis gegen den Zwischenstand. Strukturelle Bearbeitungen, Importe und Undo/Redo erscheinen als eigene Schnitte. JSONL exportiert beides mit Formatversion.

`export` mit `kind=replay` schreibt nummerierte PNGs und eine `timeline.json`. `kind=mp4` erzeugt zusätzlich das Video. Mit `seconds`, `fps`, `size`, `grid`, `labels`, `chapters`, `start_revision` und `animation_seconds` lässt sich der Schnitt einstellen. Der Modus `protocol` gewichtet die Anzeigedauer nach den tatsächlich gemessenen Abständen und passt sie an die gewählte Gesamtdauer an. Der Modus `timelapse` verteilt die Dauer auf die Operationen und hält Kapitel länger. Sind mehr Zeichenoperationen als verfügbare Videoframes ausgewählt, meldet der Server die benötigte Mindestdauer. So bleibt jede ausgewählte Operation sichtbar.

Alle Ausgaben landen in `workspace/exports/<projekt>/rev-<revision>/` in einem eigenen Exportordner. Die SQLite-Datei bleibt die editierbare Quelle und kann nach einem Neustart weiterverwendet werden.

## Frames gemeinsam prüfen

Den Frame-Reviewer aus dem Projektstamm starten.

```bash
uv run --project pixel-art-mcp python -B pixel-art-mcp/scripts/frame_review.py
```

[Frame-Reviewer öffnen](http://127.0.0.1:8766/). Figur, Animation und Richtung auswählen, die Frames einzeln durchgehen oder abspielen. Mit der Maus einen Kreis oder eine Freihand-Markierung zeichnen, einen Kommentar ergänzen und speichern.

Codex kann die gespeicherten Kommentare unter `pixel-art-mcp/workspace/frame-reviews/feedback.md` und `reviews.json` lesen. Zu jedem Kommentar gehören der ursprüngliche Frame, ein markiertes Vorschaubild, die Atlasposition und die Markierungspunkte im ungespiegelten Pixelraster. Die Dateien bleiben bei einem Neustart erhalten.
