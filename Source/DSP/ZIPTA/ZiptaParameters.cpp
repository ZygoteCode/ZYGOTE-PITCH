#include "DSP/ZIPTA/ZiptaParameters.h"

namespace zygote::pitch
{
const char* modeName (ProcessingMode m) noexcept
{
    switch (m)
    {
        case ProcessingMode::Transparent:       return "Transparent";
        case ProcessingMode::Vocal:             return "Vocal";
        case ProcessingMode::Polyphonic:        return "Polyphonic";
        case ProcessingMode::Monophonic:        return "Monophonic";
        case ProcessingMode::TransientPreserve: return "Transient Preserve";
        case ProcessingMode::Creative:          return "Creative";
        case ProcessingMode::Extreme:           return "Extreme";
        case ProcessingMode::Count:             break;
    }
    return "Vocal";
}

const char* qualityName (QualityMode q) noexcept
{
    switch (q)
    {
        case QualityMode::Eco:           return "Eco";
        case QualityMode::LowLatency:    return "Low Latency";
        case QualityMode::Balanced:      return "Balanced";
        case QualityMode::High:          return "High Quality";
        case QualityMode::Ultra:         return "Ultra";
        case QualityMode::OfflineMaster: return "Offline Master";
        case QualityMode::Count:         break;
    }
    return "Balanced";
}

const char* algorithmName (Algorithm a) noexcept
{
    switch (a)
    {
        case Algorithm::Auto:         return "Auto";
        case Algorithm::PhaseVocoder: return "Phase Vocoder";
        case Algorithm::Psola:        return "PSOLA";
        case Algorithm::Granular:     return "Granular";
        case Algorithm::Hybrid:       return "Hybrid";
        case Algorithm::Count:        break;
    }
    return "Auto";
}

const char* stereoModeName (StereoMode s) noexcept
{
    switch (s)
    {
        case StereoMode::Linked:      return "Linked";
        case StereoMode::Independent: return "Independent";
        case StereoMode::MidSide:     return "Mid/Side";
        case StereoMode::Count:       break;
    }
    return "Linked";
}

const char* integrityModeName (IntegrityMode i) noexcept
{
    switch (i)
    {
        case IntegrityMode::Manual:   return "Manual";
        case IntegrityMode::Assisted: return "Assisted";
        case IntegrityMode::Adaptive: return "Adaptive";
        case IntegrityMode::Count:    break;
    }
    return "Adaptive";
}

ModeStrategy strategyFor (ProcessingMode m) noexcept
{
    //                                           preferred                psola  tSens  tBlend corrDb ovl
    switch (m)
    {
        case ProcessingMode::Transparent:       return { Algorithm::PhaseVocoder, false, 0.5, 0.0, 24.0, 2 };
        case ProcessingMode::Vocal:             return { Algorithm::PhaseVocoder, false, 0.6, 0.0, 24.0, 1 };
        case ProcessingMode::Polyphonic:        return { Algorithm::PhaseVocoder, false, 0.5, 0.0, 18.0, 1 };
        case ProcessingMode::Monophonic:        return { Algorithm::PhaseVocoder, false, 0.5, 0.0, 24.0, 1 };
        case ProcessingMode::TransientPreserve: return { Algorithm::PhaseVocoder, false, 0.9, 0.6, 18.0, 1 };
        case ProcessingMode::Creative:          return { Algorithm::Granular,     false, 0.3, 0.0, 30.0, 1 };
        case ProcessingMode::Extreme:           return { Algorithm::PhaseVocoder, false, 0.7, 0.0, 30.0, 2 };
        case ProcessingMode::Count:             break;
    }
    return strategyFor (ProcessingMode::Vocal);
}

ZiptaParameters modeDefaults (ProcessingMode m) noexcept
{
    ZiptaParameters p;
    p.mode = m;
    switch (m)
    {
        case ProcessingMode::Transparent:
            p.preserve = 1.0; p.transientPreserve = 0.5; p.preserveConsonants = 1.0; p.preserveBreath = 1.0;
            p.formantSmoothness = 0.3; p.quality = QualityMode::High;
            break;
        case ProcessingMode::Vocal:
            p.preserve = 1.0; p.transientPreserve = 0.5; p.preserveConsonants = 1.0; p.preserveBreath = 1.0;
            p.formantSmoothness = 0.3; p.quality = QualityMode::Balanced;
            break;
        case ProcessingMode::Polyphonic:
            p.preserve = 0.0; p.transientPreserve = 0.5; p.preserveConsonants = 0.0; p.preserveBreath = 0.0;
            p.formantSmoothness = 0.2; p.quality = QualityMode::High;
            break;
        case ProcessingMode::Monophonic:
            p.preserve = 1.0; p.transientPreserve = 0.4; p.preserveConsonants = 0.8; p.preserveBreath = 0.8;
            p.formantSmoothness = 0.3; p.quality = QualityMode::Balanced;
            break;
        case ProcessingMode::TransientPreserve:
            p.preserve = 0.0; p.transientPreserve = 1.0; p.preserveConsonants = 0.0; p.preserveBreath = 0.0;
            p.formantSmoothness = 0.2; p.quality = QualityMode::Balanced;
            break;
        case ProcessingMode::Creative:
            p.preserve = 0.5; p.transientPreserve = 0.2; p.preserveConsonants = 0.0; p.preserveBreath = 0.0;
            p.formantSmoothness = 0.1; p.quality = QualityMode::LowLatency;
            break;
        case ProcessingMode::Extreme:
            p.preserve = 1.0; p.transientPreserve = 0.6; p.preserveConsonants = 1.0; p.preserveBreath = 1.0;
            p.formantSmoothness = 0.6; p.quality = QualityMode::Ultra;
            break;
        case ProcessingMode::Count:
            break;
    }
    return p;
}

} // namespace zygote::pitch
