# Wie Modalis funktioniert – zum Nachvollziehen ohne Programmierkenntnisse

## Das große Bild

```
                 ┌──────────────── Bitwig ────────────────┐
  MIDI-Noten ───►│                                        │
  Audio ────────►│  plugin.cc   (die "Hülle")             │───► Audio raus
  Regler ───────►│     │                                  │
                 │     ▼                                  │
                 │  engine.cc   (die Klangmaschine)       │
                 │     │            │                     │
                 │     ▼            ▼                     │
                 │  theory.cc    modal_tone.cc  ×4        │
                 │  (Akkorde)    (je 15 Moden)            │
                 └────────────────────────────────────────┘
```

Das Projekt ist in drei Schichten geteilt – genau wie die Teams bei einem
DAW-Hersteller:

| Schicht | Ordner | Aufgabe | Weiß nichts von … |
|---|---|---|---|
| Musiklogik | `src/music` | Skalen, Akkorde, Umkehrungen, welche Taste gerade gilt | Audio, Bitwig |
| Klang (DSP) | `src/dsp` | Resonator, Klick, Glide, Limiter | Bitwig |
| Hülle | `src/plugin` | Verbindung zur DAW: Regler, Noten, Speichern, Remote-Seiten | wie der Klang entsteht |

Der Vorteil: Musiklogik und Klang lassen sich **ohne DAW testen**
(`tests/test_main.cc`), und die Hülle kann später durch eine andere ersetzt
werden (z. B. VST3 oder eine eigene Oberfläche), ohne den Klang anzufassen.

## Der Weg eines Tons

1. **Note kommt an** (`plugin.cc` → `Engine::NoteOn`): Die Taste wird im
   Notenstapel gemerkt (`note_stack.h`). Ist Glide passend eingestellt, wird
   vermerkt, dass der nächste Tonwechsel gleiten soll. Ist der Klick an, wird
   seine Stärke aus der Velocity gemerkt.
2. **Akkord bestimmen** (`Engine::UpdateTargets` → `theory.cc`):
   - Taste auf die Skala runden → „Skalenschritt“ (z. B. D in C-Dur = Stufe II).
   - Einstellungen dieser Stufe holen: Akkordtyp, Umkehrung, Oktavlage.
   - Akkord bauen: leitereigen, also nur Töne der Skala (Dreiklang = Stufe +2 +4).
   - Ergebnis: bis zu 4 Zieltonhöhen.
3. **Glide** (`RenderBlock`, Abschnitt 1): Die tatsächliche Tonhöhe jedes der
   4 Töne bewegt sich Richtung Ziel. Grundton gleitet zu Grundton, Terz zu
   Terz – deshalb bleibt die Reihenfolge der Akkordtöne immer gleich.
4. **Anregung** (Abschnitte 3 und 4):
   - Das Audiosignal geht durch einen Tiefpass (Brightness öffnet ihn) – Formel aus Rings.
   - Der Klick ist ein einzelner Impuls durch einen zweiten Tiefpass – ebenfalls Rings.
5. **Resonator** (`modal_tone.cc`): Pro Ton 15 Bandpassfilter. Ihre Frequenzen
   liegen auf der Obertonreihe des Tons, „Structure“ verbiegt die Abstände
   (harmonisch → glockenartig), „Damping“ bestimmt die Ausklingzeit,
   „Brightness“ wie schnell hohe Moden verstummen, „Position“ den Anschlagpunkt.
   Ungerade Moden gehen nach links, gerade nach rechts → Stereo wie bei Rings.
6. **Limiter** (Abschnitt 5): Weicher Begrenzer aus Rings, damit Akkorde nicht übersteuern.
7. **Mix und Ausgang** (Abschnitt 6).

## Was vom Original übernommen und was neu ist

| Teil | Herkunft |
|---|---|
| Bandpassfilter (`stmlib/dsp/filter.h`) | Original, unverändert |
| Modenberechnung, Damping, Brightness, Structure, Position | Original (`rings/dsp/resonator.cc`), leicht angepasst |
| Anregungsfilter, Klick, Limiter | Formeln aus `rings/dsp/part.cc` und `limiter.h` |
| Freie Abtastrate (44,1 / 48 / 96 kHz klingen gleich) | **neu** |
| Skalen, Akkorde, Umkehrungen, Oktavlagen | **neu** |
| Mono-MIDI, Last Note Priority, Glide | **neu** |
| CLAP-Hülle, Remote-Control-Seiten | **neu** |

**Geprüft:** Der angepasste Resonator liefert bei 48 kHz *bitgenau* dieselben
Werte wie der Original-Code von Rings (verglichen mit 12 und 28 Moden).

## Warum in dieser Reihenfolge gebaut wurde

1. **Erst den Original-Code lesen**, bevor etwas geschrieben wird – damit klar
   ist, welche Stelle man austauschen muss (die Modenfrequenzen) und welche man
   unverändert lässt (Filter, Klangformeln).
2. **Den Resonator zuerst portieren und gegen das Original prüfen.** Wenn später
   etwas falsch klingt, wissen wir: Der Kern ist es nicht.
3. **Musiklogik getrennt und mit Tests** – Akkorde lassen sich exakt prüfen
   (D-F-A-C ist richtig oder falsch), ganz ohne Zuhören.
4. **Dann die Engine**, die beides verbindet, mit Tests für Tonhöhe, Glide und
   Last Note Priority (per Frequenzanalyse, nicht per Gehör).
5. **Zuletzt die CLAP-Hülle** und ein Mini-Host, der das fertige Plugin lädt
   wie eine DAW.
6. **Automatischer Build auf GitHub**, weil der Mac-Build nur auf einem Mac
   gemacht werden kann.

## Dateien im Überblick

| Datei | Inhalt |
|---|---|
| `src/music/theory.*` | Kirchentonarten, Runden auf die Skala, Akkordbau |
| `src/music/note_stack.h` | gehaltene Tasten, Last Note Priority |
| `src/dsp/modal_tone.*` | ein Ton = 15 Moden (aus Rings) |
| `src/dsp/engine.*` | alles zusammen: Akkord → Glide → Anregung → 4 Töne → Limiter |
| `src/dsp/rings_luts.cc` | zwei Tabellen aus Rings |
| `src/plugin/params.h` | Parameter-IDs (nie umnummerieren!) |
| `src/plugin/plugin.cc` | CLAP-Hülle: Parameter, Noten, Remote-Seiten, Speichern |
| `third_party/mutable/stmlib` | Filter und Hilfsfunktionen von Mutable, unverändert |
| `tests/test_main.cc` | Tests für Akkorde, Glide, Tonhöhe, Stabilität |
| `tests/host_test.cc` | lädt das Plugin wie eine DAW |
| `.github/workflows/build.yml` | automatischer Build für macOS/Windows/Linux |

## Ideen für spätere Versionen

- Mehr Moden pro Ton (z. B. 30) als Qualitätsschalter
- Kammfilter-Modus („sympathische Saiten“) als zweites Klangmodell
- Glide mit Vorverzögerung (geplante Latenz, damit der Glide früher beginnt)
- Eigene Oberfläche mit Drehreglern in Blau-Grün
