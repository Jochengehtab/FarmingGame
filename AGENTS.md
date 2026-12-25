# Projektregeln

## Pflicht für Grafiken und Animationen

- Verwende bei jedem Auftrag zu Spielgrafiken, Pixel-Art oder Animationen den MCP-Server `pixelart`. Das gilt auch für Teilaufgaben in Codeaufträgen, für alle Subagenten und unabhängig von Aufwand, Zeitdruck oder Bildanzahl.
- Erstelle und bearbeite die Grafiken und Bewegungen selbst über `pixelart`. Das umfasst auch bestehende Sprites, Ausbaustufen, Ausrüstung, Gebäude, Gelände, UI-Grafiken, Effekte und ganze Szenen. Ein einzelner Testaufruf oder eine nachträgliche Vorschau erfüllt diese Pflicht bei Gestaltungsarbeiten nicht.
- Skripte dürfen MCP-Aufrufe automatisieren, Exporte verlustfrei zu Spritesheets zusammenstellen, ins Spiel einbinden und testen. Ersetze die Gestaltung im MCP weder durch eigene Zeichen- oder Overlay-Skripte noch durch Bildgeneratoren.
- Prüfe die letzte Fassung im MCP mit `preview`, bei Animationen zusätzlich mit `analyze` und vor dem Export mit `review`. Nenne im Abschlussbericht kurz die verwendeten MCP-Werkzeuge und die geprüften Ergebnisse.
- Ist der Server nicht erreichbar oder fehlt eine Funktion, prüfe zuerst die lokale Einrichtung und mögliche Lösungen mit `pixelart`. Bleibt die Arbeit blockiert, melde den konkreten Grund. Wechsle das Verfahren nur mit ausdrücklicher Zustimmung des Nutzers.

Zeichne neue Sprites und Animationsframes in `pixelart` von Hand auf dem Pixelraster. Verwende passende bestehende Paletten. Prüfe Ausbaustufen in den verwendeten Blickrichtungen und Bewegungen auch im Spiel.

## Codeänderungen

Den Git-Diff so klein wie möglich halten. Nur die Zeilen ändern, die für die Aufgabe nötig sind. Bestehende Formatierung, Einrückung und Zeilenenden beibehalten. Umbenennungen, Umstrukturierungen und Formatierungsänderungen nur vornehmen, wenn die Aufgabe sie erfordert. Vor Abschluss den Diff mit `git diff` prüfen und unnötige Zeilenänderungen aus der eigenen Arbeit entfernen.

## Commits

Nach Möglichkeit jeden konkreten Fortschritt in einem eigenen kleinen Commit festhalten. In der Commit-Nachricht das Ergebnis kurz benennen, damit sich daraus Devlogs erstellen lassen.
