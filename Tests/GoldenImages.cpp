#include "GoldenImages.h"

namespace GoldenImages
{
const EACPModels::Render::GoldenStore& goldenStore()
{
    static const auto store = EACPModels::Render::GoldenStore {
        .goldens = eacp::FilePath {EACP_MODELS_GOLDEN_DIRECTORY},
        .output = eacp::FilePath {EACP_MODELS_GOLDEN_OUTPUT_DIRECTORY}};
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
