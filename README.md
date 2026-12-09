# Modalis

Ein modaler Resonator als CLAP-Plugin, gebaut auf dem Resonator von
Mutable Instruments **Rings**. Statt einer festen Obertonreihe spielt Modalis
**leitereigene Akkorde** in den sieben Kirchentonarten: Jeder Akkordton ist eine
eigene Bank aus 15 resonanten Filtern („Moden“).

- Anregung über das Audiosignal der Spur (Effekt-Betrieb) und/oder einen Klick bei MIDI-Noten
- MIDI mono mit *Last Note Priority*, Glide (Aus / Immer / nur Legato)
- Pro Stufe einstellbar: Akkordtyp, Umkehrung, Oktavlage
- Bedienung über Bitwigs Remote-Control-Seiten (auch mit Push 2 / DrivenByMoss)

## Installation (macOS)

1. Auf GitHub im Repository oben auf **Actions** gehen und den obersten grünen Lauf öffnen.
2. Unten bei **Artifacts** auf **Modalis-macOS** klicken (Anmeldung bei GitHub nötig).
3. Die heruntergeladene Zip-Datei entpacken: Darin liegt `Modalis.clap.zip`,
   auch diese entpacken. Jetzt hast du `Modalis.clap`.
4. `Modalis.clap` in den Ordner `~/Library/Audio/Plug-Ins/CLAP/` legen
   (Finder → Gehe zu → Gehe zum Ordner … → Pfad einfügen; Ordner `CLAP` ggf. anlegen).
5. **Einmalig** im Terminal ausführen, damit macOS das unsignierte Plugin lädt:

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/Modalis.clap
   ```

   **Tipp:** Bitwig merkt sich Plugins, die einmal nicht geladen werden konnten.
   Lege Modalis deshalb in den Benutzer-Ordner `~/Library/Audio/Plug-Ins/CLAP/`.
6. In Bitwig: Einstellungen → *Locations* → bei den Plug-in-Ordnern prüfen, dass
   der CLAP-Ordner gelistet ist, dann neu scannen. Modalis erscheint unter
   den Audio-Effekten.

Das Plugin ist ein „Universal Binary“ und läuft auf Intel- und Apple-Silicon-Macs.

## Benutzung in Bitwig

- **Als Effekt:** Auf eine Audio- oder Instrumentenspur legen. Das Audiosignal
  regt den Resonator an (Drums, Rauschen, Plucks funktionieren gut).
- **Als Instrument:** Auf eine Instrumentenspur legen (ohne Instrument davor).
  MIDI-Noten wählen den Akkord und lösen den Klick aus.
- Die Regler liegen auf sechs Remote-Control-Seiten:

| Seite | Regler |
|---|---|
| Resonator | Structure, Brightness, Damping, Position (Plätze 5–8 frei für die Modellwahl) |
| Pegel | Eingang, Klick, Stereo, Mix, Ausgang |
| Spielweise | Grundton, Modus, Stufe, Oktave, MIDI an/aus, Klick an/aus, Glide-Modus, Glidezeit |
| Akkorde | Akkordtyp für Stufe I … VII |
| Umkehrungen | Umkehrung für Stufe I … VII |
| Oktavlagen | Oktavlage (−1/0/+1) für Stufe I … VII |

**Wie die Noten entstehen:** Die gespielte Note wird auf die Skala (Grundton +
Modus) gerundet – liegt sie genau zwischen zwei Skalentönen, wird abgerundet.
Ihre Stufe bestimmt, welcher Akkord erklingt, z. B. in C-Ionisch: Taste D →
Stufe II → Dreiklang D-F-A. Ist **MIDI aus**, wählst du Stufe und Oktave mit
den Reglern „Stufe“ und „Oktave“.

**Stereo:** Wie bei Rings gehen ungerade Moden nach links, gerade nach rechts.
Steht Position auf 50 %, fallen die geraden Moden weg (Anschlag in der Mitte) –
der Regler „Stereo“ mischt deshalb einen Teil jeder Seite in die andere
(0 % = mono, 100 % = harte Trennung wie Rings mit zwei Kabeln).

## Hörvergleich mit dem Original (Cardinal / VCV Rack)

Rings mit Polyphonie 4 nutzt 12 Moden pro Stimme, Modalis 15 pro Ton – der Klang
ist also sehr ähnlich, aber nicht identisch. Für den Vergleich in Modalis
„Akkord I“ auf **Einzelton** stellen und Structure/Brightness/Damping/Position
auf dieselben Werte wie bei Rings.

## Selbst bauen

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

Wie der Code aufgebaut ist und was wo passiert: [docs/ARCHITEKTUR.md](docs/ARCHITEKTUR.md).

## Lizenz

MIT. Enthält Code von Mutable Instruments (Emilie Gillet), ebenfalls MIT –
siehe [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Modalis ist kein Produkt
von Mutable Instruments.
