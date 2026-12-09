# Fremder Code in Modalis

Modalis ist ein eigenständiges Projekt und steht in keiner Verbindung zu
Mutable Instruments. „Mutable Instruments“ und „Rings“ sind Marken ihrer Inhaberin.

## Mutable Instruments Rings / stmlib

- Quelle: https://github.com/pichenettes/eurorack (Commit `f4cfa76`) und
  https://github.com/pichenettes/stmlib (Commit `d18def8`)
- Autorin: Emilie Gillet
- Lizenz: MIT (Text in `third_party/mutable/LICENSE-stmlib.txt` und in den Dateiköpfen)

| Datei in Modalis | Herkunft | Zustand |
|---|---|---|
| `third_party/mutable/stmlib/**` | stmlib | unverändert |
| `src/dsp/rings_luts.cc` | `rings/resources.cc` | Auszug: zwei Tabellen, Werte unverändert |
| `src/dsp/modal_tone.h/.cc` | `rings/dsp/resonator.h/.cc` | angepasst (freie Abtastrate, ungerade Modenzahl, addierende Ausgabe) |
| `src/dsp/engine.cc` | `rings/dsp/part.cc`, `rings/dsp/limiter.h` | Formeln für Anregungsfilter, Klick und Limiter übernommen |

## CLAP

- Quelle: https://github.com/free-audio/clap (Version 1.2.11), MIT-Lizenz.
  Wird beim Bauen automatisch heruntergeladen, liegt nicht im Repository.
