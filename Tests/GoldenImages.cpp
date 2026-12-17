#include "GoldenImages.h"

namespace GoldenImages
{
const BlenderSupport::Render::GoldenStore& goldenStore()
{
    static const auto store = BlenderSupport::Render::GoldenStore {
        .goldens = eacp::FilePath {BLENDER_GOLDEN_DIRECTORY},
        .output = eacp::FilePath {BLENDER_GOLDEN_OUTPUT_DIRECTORY}};
    return store;
}

Image loadGolden(std::string_view family, std::string_view name)
{
    return goldenStore().load(family, name);
}

bool matchesGolden(const Image& actual,
                   std::string_view name,
                   const Tolerance& tolerance)
{
    return goldenStore().matches(actual, name, tolerance);
}

void saveRender(const Image& image, std::string_view name)
{
    goldenStore().saveRender(image, name);
}
} // namespace GoldenImages
