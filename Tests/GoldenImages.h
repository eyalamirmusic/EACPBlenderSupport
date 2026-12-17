#pragma once

#include <BlenderSupportRender/Analysis/ImageComparison.h>

#include <string_view>

// The suite's goldens through the library's GoldenStore: Tests/Goldens, with
// failures written under the build's GoldenOutput directory.
namespace GoldenImages
{
using eacp::Graphics::Image;
using Tolerance = BlenderSupport::Render::ImageTolerance;
using Comparison = BlenderSupport::Render::ImageComparison;
using BlenderSupport::Render::backendFamily;
using BlenderSupport::Render::compareImages;
using BlenderSupport::Render::differenceImage;
using BlenderSupport::Render::drawsOnSoftwareRasteriser;
using BlenderSupport::Render::isSoftwareRasteriser;
using BlenderSupport::Render::toleranceOnThisDevice;
using BlenderSupport::Render::updatingGoldens;

const BlenderSupport::Render::GoldenStore& goldenStore();

// Goldens/<family>/<name>.png, or an invalid image when there is none.
Image loadGolden(std::string_view family, std::string_view name);

bool matchesGolden(const Image& actual,
                   std::string_view name,
                   const Tolerance& tolerance = {});

void saveRender(const Image& image, std::string_view name);
} // namespace GoldenImages
