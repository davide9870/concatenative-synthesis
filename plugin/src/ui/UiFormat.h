#pragma once

// Testo dei valori mostrati sotto i knob e nei campi numerici, nello stile di Live
// (tre cifre significative, unità dopo uno spazio: "926 ms", "73.7 ms", "1.00 kHz", "0.0 dB", "0.00 st").

#include "cs/Parameters.h"

#include <optional>
#include <string>

namespace cs::ui
{

// Valore reale -> testo, secondo l'unità del parametro.
std::string formatValue(const ParamSpec& spec, float value, bool withUnit = true);

// Testo -> valore reale (accetta "1.2k", "-6", "250 ms", "C", "L20"...). nullopt se non è un numero.
std::optional<float> parseValue(const ParamSpec& spec, const std::string& text);

// Tre cifre significative (Live): 0.00, 1.00, 50.0, 926, 1250.
std::string threeDigits(double v);

} // namespace cs::ui
