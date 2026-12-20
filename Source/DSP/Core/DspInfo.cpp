#include "DSP/Core/DspInfo.h"

namespace zygote::pitch
{
#ifndef ZPITCH_DSP_VERSION
 #error "ZPITCH_DSP_VERSION is set by Source/DSP/CMakeLists.txt from the project version"
#endif

const char* DspInfo::versionString() noexcept { return ZPITCH_DSP_VERSION; }
const char* DspInfo::architectureName() noexcept { return "ZIPTA - ZYGOTE Identity-Preserving Transformation Architecture"; }

} // namespace zygote::pitch
