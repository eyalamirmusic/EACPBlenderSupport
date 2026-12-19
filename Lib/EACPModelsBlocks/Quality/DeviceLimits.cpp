#include "DeviceLimits.h"

#include <eacp/Core/Platform/Platform.h>
#include <eacp/Core/Utils/Strings.h>

namespace EACPModels::Blocks
{
bool isWarpOnArm64()
{
    static const auto warp = eacp::Platform::architectureName() == "arm64"
                             && eacp::Strings::contains(GPU::Device::shared().name(),
                                                        "Basic Render Driver");
    return warp;
}
} // namespace EACPModels::Blocks
