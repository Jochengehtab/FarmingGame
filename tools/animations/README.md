# Morgenhain · Animationsstudio

Die Windows-App liest die Sprites und Zeitangaben direkt aus dem Spielprojekt. Die EXE bleibt in `tools/animations`. Bauen und prüfen mit Windows PowerShell und .NET Framework 4.8.

```powershell
.\Build.ps1
.\Build.ps1 -Test
.\Morgenhain-Animationen.exe
```

**F5** lädt die Grafiken neu. **Leertaste** pausiert, **←** und **→** blättern. Mit einem Folgeclip und **Schnitt** springst du zum letzten Bild vor dem Wechsel. Die Vorschau zeigt die einzelnen Spritefolgen. Fahrt, Treffer, Tiefenbewegung und andere zur Laufzeit berechnete Effekte hängen im Spiel von der Szene ab. Streckenabhängige Bewegungen haben hier eine feste Geschwindigkeit.

Ein Klick ins Bild markiert die Stelle, ein Rechtsklick entfernt die Markierung. Beim Schreiben bleibt der Kommentar am gewählten Bild. Mit der Auswahl rechts lässt sich der Bezug auf die ganze Animation oder Figur ändern. **Strg+Enter** speichert lokal und übergibt den Text mit Bilddaten an die Warteschlange des verbundenen Codex-Chats. Ein Klick im Verlauf öffnet die Stelle erneut. Bei einem Fehler lässt sich der Versand wiederholen.

## Chat verbinden

Ohne lokale Bindung bleiben Kommentare auf dem PC. Im gewünschten Codex-Thread einmal aus dem Programmordner ausführen.

```powershell
Start-Process -FilePath .\Morgenhain-Animationen.exe -ArgumentList @('--bind', $env:CODEX_THREAD_ID, ('"{0}"' -f (Get-Command codex.exe).Source)) -WindowStyle Hidden -Wait
```

Beim nächsten Start zeigt die App die ersten acht Zeichen der Chat-ID. Die Bindung und die Kommentare liegen unter `%LOCALAPPDATA%\Morgenhain\Animationen`. Die Tests verwenden ein eigenes temporäres Verzeichnis und einen simulierten Empfänger.
