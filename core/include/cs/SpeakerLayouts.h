#pragma once

// Layout degli altoparlanti dello Speaker Setup (§4, §2.9).
// Azimut in gradi: 0 = fronte, positivi verso destra. Ordine = ordine dei canali di uscita.

#include <string>
#include <vector>

namespace cs
{

enum class SpeakerLayout
{
    Stereo = 0,
    Quad,                 // 4.0: L R Ls Rs
    OctFrontCentre,       // 8.0, ottagono con centro frontale, ordine circolare
    OctFrontPairPairwise, // 8.0, coppia frontale, ordine a coppie L/R
    OctFrontPairCircular, // 8.0, coppia frontale, ordine circolare
    SevenPlusBackCentre,  // 7.0 + Cb: L R C Lss Rss Lrs Rrs Cb
    NumLayouts
};

struct Speaker
{
    std::string label;
    float azimuthDeg = 0.0f;
    float elevationDeg = 0.0f;
    float distance = 1.0f;
};

const std::vector<Speaker>& speakersFor(SpeakerLayout layout);
int numChannelsFor(SpeakerLayout layout);
SpeakerLayout layoutFromIndex(int index); // indice del parametro SpeakerLayout, con clamp

} // namespace cs
