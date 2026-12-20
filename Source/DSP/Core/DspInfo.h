#pragma once

namespace zygote::pitch
{
/** Version of the DSP library (kept equal to the project version in CMakeLists.txt). */
struct DspInfo
{
    static const char* versionString() noexcept;
    static const char* architectureName() noexcept;
};

} // namespace zygote::pitch
