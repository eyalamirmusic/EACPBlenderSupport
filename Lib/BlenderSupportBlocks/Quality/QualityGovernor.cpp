#include "QualityGovernor.h"

namespace BlenderSupport::Blocks
{
QualityGovernor::QualityGovernor(const Settings& settingsToUse)
    : settings(settingsToUse)
    , level(settingsToUse.startLevel)
    , framesLeftToSettle(settingsToUse.framesToSettle)
{
}

bool QualityGovernor::addFrame(double gpuMilliseconds)
{
    if (gpuMilliseconds <= 0.0)
        return false;

    if (framesLeftToSettle > 0)
    {
        --framesLeftToSettle;
        return false;
    }

    windowTotal += gpuMilliseconds;
    ++framesInWindow;

    auto isWindowFull = framesInWindow >= settings.windowFrames
                        || (framesInWindow >= settings.minimumWindowFrames
                            && windowTotal >= settings.windowMilliseconds);

    if (!isWindowFull)
        return false;

    auto average = windowTotal / framesInWindow;
    windowTotal = 0.0;
    framesInWindow = 0;
    ++windowsSeen;

    auto isClimbing = !hasComeDown && windowsSeen <= settings.climbingWindows;
    auto next = level;

    if (average > settings.budgetMilliseconds * settings.collapseFactor)
        next = 0;
    else if (average > settings.budgetMilliseconds)
        next = level > 0 ? level - 1 : 0;
    else if (isClimbing && average < settings.headroomMilliseconds
             && level + 1 < settings.numLevels)
        next = level + 1;

    if (next == level)
    {
        ++steadyWindows;
        return false;
    }

    hasComeDown = hasComeDown || next < level;
    level = next;
    steadyWindows = 0;
    framesLeftToSettle = settings.framesToSettle;
    return true;
}

bool QualityGovernor::hasDecided() const
{
    return steadyWindows >= settings.windowsToDecide;
}
} // namespace BlenderSupport::Blocks
