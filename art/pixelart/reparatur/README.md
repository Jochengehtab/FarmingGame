# Reparaturphasen

Die Stufen 1 bis 3 zeigen unterschiedliche Schäden, die Stufen 4 bis 6 die intakte Figur mit zunehmender Ausrüstung. Der Zustand folgt der Ausbildungsstufe und ist unabhängig von den aktuellen Lebenspunkten.

Für den Blumenhelden enthält [blumenheld.zip](blumenheld.zip) die Pixelart-MCP-Projekte für alle sechs Stufen. Die Clips heißen in dieser Reihenfolge `bruch`, `flickwerk`, `naht`, `rose`, `tau` und `sonne`. In `index.json` verweist `sheet` auf `assets/<sheet>_<Stufe>.png`. Die Einträge in `frames` geben pro Bild den Ausschnitt als `[x, y, Breite, Höhe]` an.

## Archiv der Technikvarianten

Der [unveränderte Stand aus PR #43](https://github.com/Jochengehtab/FarmingGame/tree/29524bf4f291ee4b618ebe32a9157a8de860ece4/assets) enthält die Varianten mit Leitungen, Schaltwerk und Kern. Die dortigen Dateien mit den Endungen `_4.png`, `_5.png` und `_6.png` gehören zur alten Stufenfolge. Die [zugehörigen Pixelart-Projekte](https://github.com/Jochengehtab/FarmingGame/tree/29524bf4f291ee4b618ebe32a9157a8de860ece4/art/pixelart) bleiben einschließlich der Archive `heimat-stufen-4-6.zip`, `leitwerke.zip` und der Kompanien erhalten.
