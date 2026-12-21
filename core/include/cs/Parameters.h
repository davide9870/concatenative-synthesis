#pragma once

// Tabella unica dei parametri del plugin (Appendice A di PROMPT-concatenative-synthesis.md).
// Usata dal plugin (APVTS), dalla CLI e dai test. Nessuna dipendenza da JUCE.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cs
{

enum class ParamType
{
    Float,  // valore continuo
    Int,    // intero
    Bool,   // Off / On
    Choice  // menu a elenco
};

struct ParamSpec
{
    std::string id;          // ID stabile (nome del parametro Live di SKataRT)
    std::string name;        // nome mostrato dall'host
    std::string group;       // sezione dell'interfaccia
    ParamType type = ParamType::Float;
    float min = 0.0f;
    float max = 1.0f;
    float def = 0.0f;        // per Choice e Bool: indice / 0-1
    float exponent = 1.0f;   // parameter_exponent di Live: v = min + (max-min) * x^exponent
    float step = 0.0f;       // 0 = continuo
    std::string unit;        // "ms", "dB", "%", "st", "Hz", ...
    std::vector<std::string> choices;
    std::string help;        // testo d'aiuto (corretto dove §8 lo richiede)
    bool automatable = true;
    bool provisional = false; // intervallo/default da misurare in SKataRT

    // Valore normalizzato 0..1 -> valore reale, con la curva di Live.
    float toValue(float normalised) const;
    // Valore reale -> normalizzato 0..1 (inversa di toValue).
    float toNormalised(float value) const;
};

// Elenco completo, in ordine stabile.
const std::vector<ParamSpec>& allParams();

// Ricerca per ID (nullptr se non esiste).
const ParamSpec* findParam(std::string_view id);

// Parametri di SKataRT volutamente esclusi dall'APVTS (comandi dell'interfaccia,
// parametri rimossi in §6, dati salvati nello stato). Servono ai test e alla documentazione.
struct ExcludedParam
{
    std::string id;
    std::string reason;
};
const std::vector<ExcludedParam>& excludedParams();

// Elenco dei descrittori selezionabili nei menu X, Y, Size e Color (§2.3).
const std::vector<std::string>& descriptorNames();

// Numero di voci del corpus.
inline constexpr int kNumVoices = 8;

// ID dei parametri per voce: VoiceGain0..7, VoiceTransp0..7, VoicePan0..7, VoiceActive0..7, VoiceSolo0..7.
std::string voiceParamId(std::string_view base, int voiceIndex);

} // namespace cs
