#pragma once
#include <array>
#include <algorithm>
namespace cosmos {
// Independent musical voicings: 10 families x 10 articulations. No randomization
// or external media. The granular and mutation banks reuse the articulation
// palette, but retain their own source/oscillator roles.
struct FactoryVoiceDesign {
    int mode,wave,filter,companionMode,companionWave,companionTune;
    float cutoff,res,attack,decay,sustain,release,companionLevel,ratio,depth;
    int colour,delay,space;
    float wet;
};
inline constexpr std::array<FactoryVoiceDesign,10> factoryVoiceDesigns{{
    {0,1,18,0,2,0, 4200,.18f,.008f,.38f,.76f,.28f,.22f,2,.10f,19,51,65,.09f}, // analog
    {1,3,8,1,0,12, 3400,.12f,.62f,1.3f,.82f,2.4f,.24f,2,.10f,30,53,68,.25f}, // pad
    {0,2,18,0,0,-12, 850,.30f,.004f,.30f,.66f,.13f,.32f,2,.10f,21,50,64,.04f}, // bass
    {2,0,4,0,3,0, 6800,.08f,.004f,.72f,.42f,.44f,.24f,2,.28f,29,52,65,.14f}, // keys
    {0,3,8,2,0,12, 3700,.25f,.003f,.18f,.08f,.25f,.18f,2,.25f,17,53,64,.11f}, // pluck
    {1,1,8,0,3,-12, 4200,.20f,.34f,1.5f,.82f,2.8f,.25f,2,.12f,31,54,69,.28f}, // cinematic
    {0,1,18,1,2,0, 4700,.28f,.013f,.42f,.76f,.32f,.22f,2,.15f,23,52,67,.12f}, // lead
    {1,3,6,3,0,7, 2900,.21f,.54f,2.1f,.75f,3.0f,.20f,3,.32f,36,55,72,.25f}, // texture
    {2,0,4,2,0,12, 9200,.06f,.002f,1.2f,.07f,1.4f,.19f,3.5f,.36f,30,52,70,.20f}, // bell
    {0,3,4,1,0,0, 2000,.08f,.045f,.8f,.67f,1.1f,.20f,2,.10f,29,50,66,.15f} // soft
}};
struct FactoryArticulation {float brightness,attack,decay,sustain,release,companion,spread,modRate,modDepth;int interval;};
inline constexpr std::array<FactoryArticulation,10> factoryArticulations{{
    {.75f,1.f,1.f,1.f,1.f,.8f,.10f,.17f,.07f,0},
    {1.15f,.7f,.65f,.85f,.7f,1.f,.18f,.31f,.10f,0},
    {.63f,1.5f,1.3f,1.f,1.4f,1.2f,.28f,.11f,.12f,12},
    {1.35f,.48f,.75f,.6f,.6f,.7f,.08f,.65f,.08f,0},
    {.9f,.8f,.42f,.35f,.8f,1.1f,.16f,.43f,.16f,7},
    {.5f,1.8f,1.7f,1.f,1.7f,.85f,.25f,.09f,.08f,0},
    {1.5f,.6f,1.f,.9f,.85f,1.35f,.12f,1.1f,.13f,12},
    {1.05f,.85f,.8f,.7f,1.1f,1.2f,.32f,.53f,.18f,0},
    {.8f,1.2f,1.5f,.95f,1.6f,.9f,.20f,.22f,.11f,7},
    {1.25f,.9f,1.15f,.8f,1.25f,1.f,.24f,.37f,.14f,0}
}};
constexpr bool isQuietFilter(int i) noexcept {
    // v1.2.3 near-silent resonant/formant/morph presets. Preserve the selected
    // filter model; blend a small, low-passed parallel support signal.
    return (i>=228&&i<260);
}
}
