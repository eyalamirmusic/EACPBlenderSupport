#pragma once

#include <EACPModelsBlocks/Quality/DeviceLimits.h>

#include <eacp/Core/Utils/Logging.h>
#include <eacp/GPU/GPU.h>

// Whether a case drawing the full PBR shaders (or the tracer's largest
// kernels) runs here: there is a device and it is not WARP on ARM64, which
// crashes on them (EACPModels::Blocks::isWarpOnArm64), where the case logs
// that it skipped.
inline bool drawsLargeShaders()
{
    if (!eacp::GPU::Device::shared().isValid())
        return false;

    if (!EACPModels::Blocks::isWarpOnArm64())
        return true;

    eacp::LOG("Skipped: WARP on ARM64 crashes on shaders this large");
    return false;
}
