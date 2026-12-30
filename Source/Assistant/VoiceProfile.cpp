#include "Assistant/VoiceProfile.h"

#include "Presets/PresetManager.h"

namespace zygote::assist
{
namespace
{
    juce::String encode (const pitch::VoicePrint& p)
    {
        juce::MemoryOutputStream bytes;
        for (float v : p.shift)
            bytes.writeShort ((short) juce::jlimit (-32000, 32000, juce::roundToInt (100.0f * v)));
        return juce::Base64::toBase64 (bytes.getData(), bytes.getDataSize());
    }

    bool decode (const juce::String& text, pitch::VoicePrint& p)
    {
        juce::MemoryOutputStream bytes;
        if (! juce::Base64::convertFromBase64 (bytes, text) || bytes.getDataSize() != 2 * p.shift.size())
            return false;
        juce::MemoryInputStream in (bytes.getData(), bytes.getDataSize(), false);
        for (float& v : p.shift)
            v = juce::jlimit (-60.0f, 60.0f, 0.01f * (float) in.readShort());
        p.learned = true;
        return true;
    }

    float sane (const juce::var& v) { const auto x = (float) (double) v; return std::isfinite (x) ? juce::jlimit (0.0f, 1.0e5f, x) : 0.0f; }
} // namespace

juce::ValueTree VoiceProfile::toTree() const
{
    juce::ValueTree t (kTreeType);
    t.setProperty ("name", name, nullptr);
    t.setProperty ("model", kModel, nullptr);
    t.setProperty ("seconds", print.seconds, nullptr);
    t.setProperty ("lowHz", print.lowHz, nullptr);
    t.setProperty ("highHz", print.highHz, nullptr);
    t.setProperty ("shift", encode (print), nullptr);
    return t;
}

VoiceProfile VoiceProfile::fromTree (const juce::ValueTree& t)
{
    VoiceProfile v;
    if (t.hasType (kTreeType) && (int) t.getProperty ("model") == kModel && decode (t.getProperty ("shift").toString(), v.print))
    {
        v.name = t.getProperty ("name").toString();
        v.print.seconds = sane (t.getProperty ("seconds"));
        v.print.lowHz = sane (t.getProperty ("lowHz"));
        v.print.highHz = sane (t.getProperty ("highHz"));
        return v;
    }
    return {};
}

juce::String VoiceProfile::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("schema", kSchemaName);
    o->setProperty ("schemaVersion", kSchemaVersion);
    o->setProperty ("model", kModel);
    o->setProperty ("name", name);
    o->setProperty ("seconds", print.seconds);
    o->setProperty ("lowHz", print.lowHz);
    o->setProperty ("highHz", print.highHz);
    o->setProperty ("shift", encode (print));
    return juce::JSON::toString (juce::var (o), false);
}

juce::Result VoiceProfile::fromJson (const juce::String& text, VoiceProfile& out)
{
    juce::var v;
    if (juce::JSON::parse (text, v).failed() || ! v.isObject() || v["schema"].toString() != kSchemaName)
        return juce::Result::fail ("This is not a ZYGOTE PITCH voice.");
    if ((int) v["schemaVersion"] > kSchemaVersion || (int) v["model"] != kModel)
        return juce::Result::fail ("This voice was recorded with another version of ZYGOTE PITCH: please record it again.");
    VoiceProfile p;
    if (! decode (v["shift"].toString(), p.print))
        return juce::Result::fail ("The voice file is damaged.");
    p.name = v["name"].toString();
    p.print.seconds = sane (v["seconds"]);
    p.print.lowHz = sane (v["lowHz"]);
    p.print.highHz = sane (v["highHz"]);
    out = p;
    return juce::Result::ok();
}

juce::File voiceDirectory() { return presets::PresetManager::getRootDirectory().getChildFile ("Voices"); }

std::vector<juce::File> savedVoices()
{
    std::vector<juce::File> out;
    const auto dir = voiceDirectory();
    if (dir.isDirectory())
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.json"))
            out.push_back (f);
    std::sort (out.begin(), out.end());
    return out;
}

juce::Result saveVoice (const VoiceProfile& voice)
{
    const auto name = juce::File::createLegalFileName (voice.name.trim());
    if (name.isEmpty())
        return juce::Result::fail ("Please enter a name for the voice.");
    const auto dir = voiceDirectory();
    if (! dir.isDirectory() && ! dir.createDirectory())
        return juce::Result::fail ("Cannot create " + dir.getFullPathName());
    const auto file = dir.getChildFile (name + ".json");
    return file.replaceWithText (voice.toJson()) ? juce::Result::ok() : juce::Result::fail ("Cannot write " + file.getFullPathName());
}
} // namespace zygote::assist
