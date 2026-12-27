# Morgenhain · Animationsstudio

Die Windows-App liest die Sprites und Zeitangaben direkt aus dem Spielprojekt. Die EXE bleibt in `tools/animations`. Bauen und prüfen mit Windows PowerShell und .NET Framework 4.8.

```powershell
.\Build.ps1
.\Build.ps1 -Test
.\Morgenhain-Animationen.exe
```

**F5** lädt die Grafiken neu. **Leertaste** pausiert, **←** und **→** blättern. Mit einem Folgeclip und **Schnitt** springst du zum letzten Bild vor dem Wechsel. Die Vorschau zeigt die einzelnen Spritefolgen. Fahrt, Treffer, Tiefenbewegung und andere zur Laufzeit berechnete Effekte hängen im Spiel von der Szene ab. Streckenabhängige Bewegungen haben hier eine feste Geschwindigkeit.

Ein Klick ins Bild markiert die Stelle, ein Rechtsklick entfernt die Markierung. Beim Schreiben bleibt der Kommentar am gewählten Bild. Die Auswahl rechts ändert den Bezug auf die ganze Animation oder Figur.

**Strg+Enter** speichert den Kommentar lokal. Für jeden Auftrag erstellt die App einen eigenen Fork des verbundenen Chats mit GPT-6.3 Astra und mittlerem Denkaufwand. Die Aufträge laufen nacheinander, damit sich Änderungen an gemeinsamen Bilddateien nicht überschreiben. Beim Schließen während einer Bearbeitung wird das Fenster minimiert.

Bei einer bestätigten Dateiänderung lädt die App die Vorschau neu. Ein Klick auf die Meldung oder den Verlauf öffnet die kommentierte Stelle. Die Zusammenfassung bleibt lokal. Nach erfolgreicher Bearbeitung löscht die App nur den zugehörigen Fork. Bei Fehlern oder offenen Fragen bleibt er mit seiner ID im Verlauf. Prüfe vor einem erneuten Versand, ob schon Änderungen vorliegen.

Unter **Live** erscheinen während der Bearbeitung die öffentlichen Zwischenmeldungen des Forks, aktuelle Planschritte und der Fortschritt von MCP-Werkzeugen. Die neueste Meldung steht oben. Du kannst währenddessen andere Figuren ansehen. Nach dem Auftrag findest du unter **Verlauf → Zwischenmeldungen** die letzten 60 Meldungen mit Uhrzeit. Entwürfe und reine Werkzeugstarts werden nicht gespeichert.

## Chat verbinden

Ohne lokale Bindung bleiben Kommentare auf dem PC. Im gewünschten Codex-Thread einmal aus dem Programmordner ausführen.

```powershell
Start-Process -FilePath .\Morgenhain-Animationen.exe -ArgumentList @('--bind', $env:CODEX_THREAD_ID, ('"{0}"' -f (Get-Command codex.exe).Source)) -WindowStyle Hidden -Wait
```

Beim nächsten Start zeigt die App die ersten acht Zeichen der Chat-ID. Die Bindung und die Kommentare liegen unter `%LOCALAPPDATA%\Morgenhain\Animationen`. Die Tests arbeiten in einem temporären Verzeichnis mit einem simulierten Codex-Server.
