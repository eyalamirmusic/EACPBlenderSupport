#pragma once

#include <EACPModelsRender/Analysis/ImageComparison.h>

#include <string_view>

// The suite's goldens through the library's GoldenStore: Tests/Goldens, with
// failures written under the build's GoldenOutput directory.
namespace GoldenImages
{
using eacp::Graphics::Image;
using Tolerance = EACPModels::Render::ImageTolerance;
using Comparison = EACPModels::Render::ImageComparison;
using EACPModels::Render::backendFamily;
using EACPModels::Render::compareImages;
using EACPModels::Render::differenceImage;
using EACPModels::Render::drawsOnSoftwareRasteriser;
using EACPModels::Render::isSoftwareRasteriser;
using EACPModels::Render::toleranceOnThisDevice;
using EACPModels::Render::updatingGoldens;

const EACPModels::Render::GoldenStore& goldenStore();

// Goldens/<family>/<name>.png, or an invalid image when there is none.
Image loadGolden(std::string_view family, std::string_view name);

bool matchesGolden(const Image& actual,
                   std::string_view name,
                   const Tolerance& tolerance = {});

void saveRender(const Image& image, std::string_view name);
} // namespace GoldenImages
