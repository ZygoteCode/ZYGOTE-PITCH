// zpitch_render - offline renderer driven by the Python validation suite (Analysis/Python).
//
//   zpitch_render --in in.wav --out out.wav [--set key=value ...]
//                 [--block N | --random-blocks SEED] [--align] [--monitor monitor.json] [--keys 0.5:57,1.0:60,2.0:-]
//                 [--learn vowels.wav]
//
// --learn makes the voice print used by voicePrint=0..1 from a recording of sung vowels, as the plug-in does.
// --keys plays MIDI notes at the given times (seconds : note number, "-" = every key up), as the plug-in would with
// MIDI set to notes.
// --align removes the reported latency (the output is flushed with silence so it has the input's
// length and is time-aligned with it). A sidecar <out>.json records the settings, the latency and
// the DSP version, so every measurement is traceable. --monitor writes every ZIPTA monitor
// snapshot taken during the render (pitch, formant and artifact indicators) as JSON.

#include "DSP/Core/DspInfo.h"
#include "DSP/ZIPTA/VoiceTake.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"
#include "WavFile.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace zygote;
using namespace zygote::pitch;

namespace
{
struct Options
{
    std::string in, out, monitor, learn;
    std::vector<std::pair<std::string, std::string>> sets;
    std::vector<std::pair<double, int>> keys; // seconds, MIDI note (-1 = none)
    int block = 512;
    bool randomBlocks = false, align = false;
    unsigned seed = 0;
};

void usage()
{
    std::fprintf (stderr,
                  "zpitch_render (ZIPTA DSP %s)\n"
                  "usage: zpitch_render --in in.wav --out out.wav [--set key=value ...]\n"
                  "                     [--block N | --random-blocks SEED] [--align] [--monitor monitor.json]\n"
                  "                     [--keys seconds:note,seconds:-,...]\n"
                  "keys: pitch fine formant preserve mode quality algorithm stereo integrity transient consonants\n"
                  "      breath brightness tilt intensity smoothness f1shift..f4shift f1gain..f4gain lfoRate\n"
                  "      lfoPitch lfoFormant midiOffset fixedNote note fixedAmount glide glideTime glideLegato mix output\n"
                  "      autoLevel bypass voicePrint breathPulse (enums by name or index)\n",
                  DspInfo::versionString());
}

std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    s.erase (std::remove_if (s.begin(), s.end(), [] (char c) { return c == ' ' || c == '/' || c == '-' || c == '_'; }), s.end());
    return s;
}

template <typename Enum>
bool parseEnum (const std::string& v, int count, const char* (*nameOf) (Enum) noexcept, Enum& out)
{
    char* end = nullptr;
    const long idx = std::strtol (v.c_str(), &end, 10);
    if (end != v.c_str() && *end == '\0' && idx >= 0 && idx < count)
    {
        out = (Enum) idx;
        return true;
    }
    for (int i = 0; i < count; ++i)
        if (lower (nameOf ((Enum) i)) == lower (v))
        {
            out = (Enum) i;
            return true;
        }
    return false;
}

bool parse (int argc, char** argv, Options& o)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return (i + 1 < argc) ? std::string (argv[++i]) : std::string(); };
        if (a == "--in") o.in = next();
        else if (a == "--out") o.out = next();
        else if (a == "--monitor") o.monitor = next();
        else if (a == "--learn") o.learn = next();
        else if (a == "--align") o.align = true;
        else if (a == "--keys")
        {
            std::stringstream list (next());
            for (std::string item; std::getline (list, item, ',');)
            {
                const auto colon = item.find (':');
                if (colon == std::string::npos) return false;
                const std::string note = item.substr (colon + 1);
                o.keys.emplace_back (std::atof (item.c_str()), note == "-" ? -1 : std::atoi (note.c_str()));
            }
        }
        else if (a == "--block") o.block = std::max (1, std::atoi (next().c_str()));
        else if (a == "--random-blocks") { o.randomBlocks = true; o.seed = (unsigned) std::strtoul (next().c_str(), nullptr, 10); }
        else if (a == "--set")
        {
            const std::string kv = next();
            const auto eq = kv.find ('=');
            if (eq == std::string::npos) return false;
            o.sets.emplace_back (kv.substr (0, eq), kv.substr (eq + 1));
        }
        else if (a == "--help" || a == "-h") return false;
        else { std::fprintf (stderr, "unknown argument: %s\n", a.c_str()); return false; }
    }
    return ! o.in.empty() && ! o.out.empty();
}

bool apply (const Options& o, ZiptaParameters& p, std::string& error)
{
    std::map<std::string, std::function<bool (const std::string&)>> setters;
    auto num = [] (double& target) {
        return [&target] (const std::string& v) {
            char* end = nullptr;
            const double d = std::strtod (v.c_str(), &end);
            if (end == v.c_str()) return false;
            target = d;
            return true;
        };
    };
    setters["pitch"] = num (p.pitchSemitones);
    setters["fine"] = num (p.pitchCents);
    setters["formant"] = num (p.formantSemitones);
    setters["preserve"] = num (p.preserve);
    setters["transient"] = num (p.transientPreserve);
    setters["consonants"] = num (p.preserveConsonants);
    setters["breath"] = num (p.preserveBreath);
    setters["brightness"] = num (p.preserveBrightness);
    setters["tilt"] = num (p.formantTilt);
    setters["intensity"] = num (p.formantIntensity);
    setters["smoothness"] = num (p.formantSmoothness);
    for (int i = 0; i < 4; ++i)
    {
        setters["f" + std::to_string (i + 1) + "shift"] = num (p.formantShift[(std::size_t) i]);
        setters["f" + std::to_string (i + 1) + "gain"] = num (p.formantGain[(std::size_t) i]);
    }
    setters["lforate"] = num (p.lfoRateHz);
    setters["lfopitch"] = num (p.pitchLfoDepth);
    setters["lfoformant"] = num (p.formantLfoDepth);
    setters["midioffset"] = num (p.midiPitchOffset);
    auto flag = [] (bool& target) {
        return [&target] (const std::string& v) { target = v == "1" || lower (v) == "true" || lower (v) == "on"; return true; };
    };
    setters["fixednote"] = flag (p.fixedNote);
    setters["note"] = num (p.fixedPitch);
    setters["fixedamount"] = num (p.fixedAmount);
    setters["glide"] = flag (p.glide);
    setters["glidetime"] = num (p.glideSeconds);
    setters["glidelegato"] = flag (p.glideLegato);
    setters["mix"] = num (p.mix);
    setters["voiceprint"] = num (p.voicePrint);
    setters["breathpulse"] = num (p.breathPulse);
    setters["output"] = num (p.outputGainDb);
    setters["autolevel"] = [&p] (const std::string& v) { p.autoLevel = v == "1" || lower (v) == "true" || lower (v) == "on"; return true; };
    setters["bypass"] = [&p] (const std::string& v) { p.bypass = v == "1" || lower (v) == "true" || lower (v) == "on"; return true; };
    setters["mode"] = [&p] (const std::string& v) { return parseEnum<ProcessingMode> (v, kNumModes, modeName, p.mode); };
    setters["quality"] = [&p] (const std::string& v) { return parseEnum<QualityMode> (v, kNumQualities, qualityName, p.quality); };
    setters["algorithm"] = [&p] (const std::string& v) { return parseEnum<Algorithm> (v, kNumAlgorithms, algorithmName, p.algorithm); };
    setters["stereo"] = [&p] (const std::string& v) { return parseEnum<StereoMode> (v, kNumStereoModes, stereoModeName, p.stereo); };
    setters["integrity"] = [&p] (const std::string& v) { return parseEnum<IntegrityMode> (v, kNumIntegrityModes, integrityModeName, p.integrity); };

    // "mode" first: it loads the mode's suggested values, which explicit keys may then override.
    for (const auto& [k, v] : o.sets)
        if (lower (k) == "mode")
        {
            ProcessingMode m;
            if (! parseEnum<ProcessingMode> (v, kNumModes, modeName, m)) { error = "bad mode " + v; return false; }
            p = modeDefaults (m);
        }
    for (const auto& [k, v] : o.sets)
    {
        const auto it = setters.find (lower (k));
        if (it == setters.end()) { error = "unknown key " + k; return false; }
        if (! it->second (v)) { error = "bad value for " + k + ": " + v; return false; }
    }
    return true;
}

std::string jsonEscape (const std::string& s)
{
    std::string r;
    for (char c : s)
    {
        if (c == '"' || c == '\\') r += '\\';
        r += c;
    }
    return r;
}
} // namespace

int main (int argc, char** argv)
{
    Options o;
    if (! parse (argc, argv, o))
    {
        usage();
        return 2;
    }
    tools::AudioData in;
    std::string error;
    if (! tools::readWav (o.in, in, error))
    {
        std::fprintf (stderr, "read failed: %s\n", error.c_str());
        return 1;
    }
    const int channels = std::min (in.numChannels(), ZiptaProcessor::kMaxChannels);
    if (channels <= 0)
    {
        std::fprintf (stderr, "no audio channels\n");
        return 1;
    }
    ZiptaParameters p;
    if (! apply (o, p, error))
    {
        std::fprintf (stderr, "%s\n", error.c_str());
        return 2;
    }

    ZiptaProcessor z;
    if (! o.learn.empty())
    {
        tools::AudioData vowels;
        if (! tools::readWav (o.learn, vowels, error))
        {
            std::fprintf (stderr, "read failed: %s\n", error.c_str());
            return 1;
        }
        const auto print = learnVoice (vowels.channels.data(), vowels.numChannels(), vowels.numSamples(), vowels.sampleRate);
        std::fprintf (stderr, "print: %s, %.1f s sung, %.0f-%.0f Hz\n", print.learned ? "learned" : "too little voice", print.seconds, print.lowHz, print.highHz);
        z.setVoicePrint (print);
    }
    z.setParameters (p);
    z.prepare (in.sampleRate, 8192, channels);
    const int latency = z.getLatencySamples();
    const int n = in.numSamples();
    const int total = n + (o.align ? latency : 0);

    std::vector<std::vector<float>> buf ((std::size_t) channels, std::vector<float> ((std::size_t) total, 0.0f));
    for (int c = 0; c < channels; ++c)
        std::copy (in.channels[(std::size_t) c].begin(), in.channels[(std::size_t) c].end(), buf[(std::size_t) c].begin());

    std::ostringstream mon;
    bool firstSnap = true;
    MonitorSnapshot snap;
    std::mt19937 rng (o.seed);
    std::uniform_int_distribution<int> lengths (1, 2048);
    std::size_t nextKey = 0;
    for (int off = 0; off < total;)
    {
        int len = std::min (total - off, o.randomBlocks ? lengths (rng) : o.block);
        while (nextKey < o.keys.size() && (int) std::lround (o.keys[nextKey].first * in.sampleRate) <= off)
        {
            // As the plug-in does at a MIDI event: the block is split there and the note handed over.
            const int note = o.keys[nextKey++].second;
            p.midiPitchOffset += (note >= 0 ? note - 60.0 : 0.0) - p.midiNoteOffset;
            p.midiNoteOffset = note >= 0 ? note - 60.0 : 0.0;
            p.midiLegato = note >= 0 && p.midiNote >= 0;
            p.midiNote = note;
            z.setParameters (p);
        }
        if (nextKey < o.keys.size())
            len = std::min (len, (int) std::lround (o.keys[nextKey].first * in.sampleRate) - off);
        float* ptr[ZiptaProcessor::kMaxChannels] {};
        for (int c = 0; c < channels; ++c)
            ptr[c] = buf[(std::size_t) c].data() + off;
        z.process (ptr, channels, len);
        off += len;
        if (! o.monitor.empty() && z.readMonitor (snap))
        {
            mon << (firstSnap ? "\n" : ",\n") << "  {\"t\": " << (double) off / in.sampleRate << ", \"inputF0\": " << snap.inputF0
                << ", \"inputConfidence\": " << snap.inputConfidence << ", \"targetF0\": " << snap.targetF0
                << ", \"outputF0\": " << snap.outputF0 << ", \"pitchErrorCents\": " << snap.pitchErrorCents
                << ", \"envelopeErrorDb\": " << snap.envelopeErrorDb << ", \"centroidShiftOct\": " << snap.centroidShiftOct
                << ", \"risk\": " << snap.risk << ", \"indicators\": [";
            for (int i = 0; i < kNumIndicators; ++i)
                mon << (i ? ", " : "") << snap.indicators[(std::size_t) i];
            mon << "], \"inputFormantHz\": [";
            for (int i = 0; i < 4; ++i)
                mon << (i ? ", " : "") << snap.inputFormantHz[(std::size_t) i];
            mon << "], \"outputFormantHz\": [";
            for (int i = 0; i < 4; ++i)
                mon << (i ? ", " : "") << snap.outputFormantHz[(std::size_t) i];
            mon << "], \"weights\": [" << snap.weightPv << ", " << snap.weightPsola << ", " << snap.weightGranular
                << "], \"strategies\": " << snap.strategies << ", \"polyphony\": " << snap.polyphony << ", \"chordShare\": " << snap.chordShare
                << ", \"recommendedQuality\": " << snap.recommendedQuality << ", \"autoLevelDb\": " << snap.autoLevelDb
                << ", \"breathSwell\": " << snap.breathSwell << ", \"voiceTrust\": " << snap.voiceTrust << "}";
            firstSnap = false;
        }
    }

    tools::AudioData out;
    out.sampleRate = in.sampleRate;
    out.channels.resize ((std::size_t) channels);
    for (int c = 0; c < channels; ++c)
    {
        const auto& b = buf[(std::size_t) c];
        const int start = o.align ? latency : 0;
        out.channels[(std::size_t) c].assign (b.begin() + start, b.begin() + start + n);
    }
    if (! tools::writeWavFloat32 (o.out, out, error))
    {
        std::fprintf (stderr, "write failed: %s\n", error.c_str());
        return 1;
    }

    std::ostringstream js;
    js << "{\n  \"tool\": \"zpitch_render\",\n  \"dspVersion\": \"" << DspInfo::versionString() << "\",\n"
       << "  \"input\": \"" << jsonEscape (o.in) << "\",\n  \"sampleRate\": " << in.sampleRate << ",\n"
       << "  \"latencySamples\": " << latency << ",\n  \"aligned\": " << (o.align ? "true" : "false") << ",\n"
       << "  \"block\": " << (o.randomBlocks ? std::string ("\"random ") + std::to_string (o.seed) + "\"" : std::to_string (o.block)) << ",\n"
       << "  \"settings\": {";
    for (std::size_t i = 0; i < o.sets.size(); ++i)
        js << (i ? ", " : "") << "\"" << jsonEscape (o.sets[i].first) << "\": \"" << jsonEscape (o.sets[i].second) << "\"";
    js << "}\n}\n";
    std::ofstream (o.out + ".json") << js.str();
    if (! o.monitor.empty())
        std::ofstream (o.monitor) << "[" << mon.str() << "\n]\n";
    std::printf ("%s", js.str().c_str());
    return 0;
}
