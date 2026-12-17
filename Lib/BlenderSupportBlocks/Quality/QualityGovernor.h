#pragma once

namespace BlenderSupport::Blocks
{
// Picks a quality level from the GPU's frame times: averaged over windows of
// frames, dropping a level when a window runs over budget (straight to 0 when
// it runs over budget * collapse), and climbing during the first windows
// while there is headroom. Once it has come down it never climbs again, so it
// cannot see-saw. The levels mean whatever the game maps them to: shadow map
// size and filter, MSAA, render scale, mesh detail.
class QualityGovernor final
{
public:
    struct Settings final
    {
        int numLevels = 3;
        // Unknown hardware starts low and climbs once it proves headroom.
        int startLevel = 0;
        double budgetMilliseconds = 25.0;
        double collapseFactor = 3.0;
        double headroomMilliseconds = 8.0;
        int windowFrames = 30;
        double windowMilliseconds = 1000.0;
        int minimumWindowFrames = 3;
        // Skipped after a change: the GPU still reports frames drawn before it.
        int framesToSettle = 5;
        int climbingWindows = 2;
        int windowsToDecide = 3;
    };

    QualityGovernor() = default;
    explicit QualityGovernor(const Settings& settingsToUse);

    // Returns whether the level changed. Frames of 0 or less are ignored.
    bool addFrame(double gpuMilliseconds);

    int getLevel() const { return level; }

    // Steady for windowsToDecide windows in a row: worth saving.
    bool hasDecided() const;

    const Settings& getSettings() const { return settings; }

private:
    Settings settings;
    int level = settings.startLevel;
    int framesLeftToSettle = settings.framesToSettle;
    int framesInWindow = 0;
    double windowTotal = 0.0;
    int windowsSeen = 0;
    int steadyWindows = 0;
    bool hasComeDown = false;
};
} // namespace BlenderSupport::Blocks
