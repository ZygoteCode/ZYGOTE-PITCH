#pragma once

namespace zygote::pitch
{
/** Version of the DSP library: the project version of CMakeLists.txt, set at build time. */
struct DspInfo
{
    static const char* versionString() noexcept;
    static const char* architectureName() noexcept;
};

} // namespace zygote::pitch
