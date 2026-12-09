// Tabellen aus Mutable Instruments Rings (MIT-Lizenz, Copyright 2015 Emilie Gillet).
// Siehe rings_luts.cc und THIRD_PARTY_NOTICES.md.

#pragma once

namespace rings {

// 257 Werte: Faktor fuer die Filterguete (Damping), ueber 4 Dekaden verteilt.
extern const float lut_4_decades[];
// 257 Werte: "Steifigkeit" - verbiegt die Obertonabstaende (Structure).
extern const float lut_stiffness[];

}  // namespace rings
