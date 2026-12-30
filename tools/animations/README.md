# Morgenhain · Animationsstudio

Die Windows-App liest die Sprites und Zeitangaben direkt aus dem Spielprojekt. Die EXE bleibt in `tools/animations`. Bauen und prüfen mit Windows PowerShell und .NET Framework 4.8.

```powershell
.\Build.ps1
.\Build.ps1 -Test
.\Morgenhain-Animationen.exe
```

Bei einer Teiländerung zeigt das Studio über der Clipauswahl, welche weiteren Posen zu prüfen sind. Es vergleicht die Pixel der einzelnen Clips mit `ArtReference.tsv`. Timing und PNG-Kompression bleiben dabei unberücksichtigt. Nach der Sichtprüfung aller betroffenen Stufen und Richtungen aktualisiert `.\Build.ps1 -Reference` die Referenz für den gesamten Katalog.

Die Bibliothek aktualisiert sich automatisch, sobald die Dateien stabil sind. Bei einem unvollständigen Export bleibt die letzte lesbare Vorschau sichtbar. **F5** lädt sofort neu. Gelöschte Figuren bleiben mit ihren Kommentaren unter **Verlauf → Alle anzeigen** auffindbar.

**Leertaste** pausiert, **←** und **→** blättern. Mit einem Folgeclip und **Schnitt** springst du zum letzten Bild vor dem Wechsel. Fahrt, Treffer, Tiefenbewegung und andere im Spiel berechnete Effekte hängen von der Szene ab.

Der Filter **Figuren · Stufen 1–6** zeigt alle reparierbaren Figuren. Die Tasten **1–6** wechseln die Stufe und behalten Bild, Pause und Zoom bei. **Mit Stufe 4 vergleichen** zeigt rechts die intakte Figur in derselben Blickrichtung. Markiere und kommentiere links. Für Kommentare aus der Zeit vor den Reparaturstufen öffnet **Original auf Stufe … ansehen** die heutige Stufe 4, 5 oder 6.

## Neue Figuren und Animationen

- Das Studio liest die Spieltabellen, die Truppenliste und die zugehörigen Projektdateien bei Änderungen neu ein.
- Für Pixelart-MCP-Exporte genügt der Exportordner mit `sheet.json` und `sheet.png` unter `art/pixelart/exports/` oder `assets/`. Pro Projekt und Clip gilt der neueste Export. Gleiche Figuren-IDs ergänzen den bestehenden Eintrag.
- Für ein gepacktes Raster verwende `assets/<id>_sprites.png` und `assets/<id>_clips.json` wie bei der Dampflibelle. `id`, `name`, `group` und `level` sind optional. Bei einer neuen Anordnung müssen die Metadaten die neuen Ausschnitte beschreiben.
- Eine einzelne PNG in `assets/characters/` oder `assets/figures/` erscheint als Grundpose. Zu `assets/characters/<id>.png` kann das Studio auch `art/pixelart/<id>.json` lesen, wenn die Clips in Projektreihenfolge ohne die Hilfspose `base` lückenlos gepackt sind.

## Kommentieren

Ein Klick ins Bild markiert die Stelle, ein Rechtsklick entfernt die Markierung. Beim Schreiben bleibt der Kommentar am gewählten Bild. Die Auswahl rechts ändert den Bezug auf die ganze Animation oder Figur.

**Strg+Enter** speichert den Kommentar lokal. Für jeden Auftrag erstellt die App einen eigenen Fork des verbundenen Chats mit GPT-6.3 Astra und mittlerem Denkaufwand. Bis zu drei unterschiedliche Figuren werden gleichzeitig bearbeitet. Weitere Kommentare zur selben Figur warten auf ihren Vorgänger. Bei mehreren laufenden Aufträgen kannst du im Live-Bereich zwischen ihnen wechseln. Beim Schließen während einer Bearbeitung wird das Fenster minimiert.

## Codex-Sitzungen

**Sitzungen** oder **Strg+J** öffnet die Aufträge aller Figuren im verbundenen Chat. Mit `Morgenhain-Animationen.exe --sessions` startest du direkt dort. Wähle **Aktiv**, **Warten**, **Fertig**, **Geändert** oder **Prüfen**. Unter **Prüfen** stehen auch ältere Aufträge ohne bestätigtes Ergebnis. **Strg+F** sucht nach Figur, Clip, Kommentar, Ergebnis, Dateipfad oder ID. **Alle** setzt die Filter zurück.

Klicke auf eine Sitzung, um das kommentierte Bild und die öffentlichen Meldungen zu sehen. Ein Klick auf die Vorschau startet oder pausiert die Animation. Die Vorschau zeigt den aktuellen Projektstand. Nach dem Löschen eines erfolgreichen Forks bleiben Ergebnis und Verlauf lokal lesbar. **Esc** führt mit deinem Entwurf zurück zur Bibliothek. Ein erneuter Start für denselben Chat öffnet die laufende Studioinstanz mit ihrer Warteschlange.

Für neue Aufträge listet das Studio alle übernommenen Dateien auf. Bei gleich großen Spritesheets erkennt es die geänderten Bilder der kommentierten Figur anhand ihrer Pixel. Klicke auf einen Eintrag unter **Geänderte Animationen**, um zum ersten betroffenen Bild zu springen. Bei älteren Sitzungen ohne Dateiliste bleibt der gespeicherte Bericht verfügbar. Kommentare aus der Zeit vor den Reparaturstufen öffnen hier direkt das Original auf Stufe 4 bis 6.

Jeder Fork arbeitet mit einer eigenen Kopie der Spieldateien und einem eigenen Pixelart-Projektordner. Die App übernimmt Ergebnisse einzeln. Bei gemeinsam genutzten Spritesheets können getrennt bearbeitete Einzelbilder zusammengeführt werden. Bei widersprüchlichen Änderungen an einem Bild oder einer anderen Datei bleibt die Spielversion erhalten. Den Pfad zur Arbeitskopie findest du dann im Verlauf. Erfolgreich abgeschlossene Arbeitskopien werden automatisch entfernt.

Bei einer bestätigten Dateiänderung lädt die App die Vorschau neu. Ein Klick auf die Meldung oder den Verlauf öffnet die kommentierte Stelle. Die Zusammenfassung bleibt lokal. Nach erfolgreicher Bearbeitung löscht die App nur den zugehörigen Fork. Bei Fehlern oder offenen Fragen bleibt er mit seiner ID im Verlauf. Prüfe vor einem erneuten Versand, ob schon Änderungen vorliegen.

Unter **Live** erscheinen während der Bearbeitung die öffentlichen Zwischenmeldungen des Forks, aktuelle Planschritte und der Fortschritt von MCP-Werkzeugen. Die neueste Meldung steht oben. Du kannst währenddessen andere Figuren ansehen. Nach dem Auftrag findest du unter **Verlauf → Zwischenmeldungen** die letzten 60 Meldungen mit Uhrzeit. Entwürfe und reine Werkzeugstarts werden nicht gespeichert.

## Chat verbinden

Ohne lokale Bindung bleiben Kommentare auf dem PC. Im gewünschten Codex-Thread einmal aus dem Programmordner ausführen.

```powershell
Start-Process -FilePath .\Morgenhain-Animationen.exe -ArgumentList @('--bind', $env:CODEX_THREAD_ID, ('"{0}"' -f (Get-Command codex.exe).Source)) -WindowStyle Hidden -Wait
```

Beim nächsten Start zeigt die App die ersten acht Zeichen der Chat-ID. Die Bindung und die Kommentare liegen unter `%LOCALAPPDATA%\Morgenhain\Animationen`. Die Tests arbeiten in einem temporären Verzeichnis mit einem simulierten Codex-Server.
