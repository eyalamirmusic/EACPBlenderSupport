#include "ShadingTables.h"

#include "SheenBrdf.h"

namespace EACPModels
{
namespace
{
Vector<float> makeRecords()
{
    auto records = Vector<float> {};
    records.resize(ShadingTables::recordCount * 4, 0.f);
    auto last = static_cast<float>(ltcTableSize - 1);

    for (int texel = 0; texel < ltcTableTexels; ++texel)
    {
        auto* inverse =
            records.data() + (ShadingTables::inverseMatrices + texel) * 4;
        for (int i = 0; i < 4; ++i)
            inverse[i] = ltcInverseMatrices[texel * 4 + i];

        auto column = texel % ltcTableSize;
        auto row = texel / ltcTableSize;
        auto roughness = static_cast<float>(column) / last;
        auto sinParameter = static_cast<float>(row) / last;
        auto nDotV = 1.f - sinParameter * sinParameter;

        auto* magnitude = records.data() + (ShadingTables::magnitudes + texel) * 4;
        magnitude[0] = ltcMagnitudes[texel * 2];
        magnitude[1] = ltcMagnitudes[texel * 2 + 1];
        magnitude[2] = sheenDirectionalAlbedo(nDotV, roughness, 256);
    }

    return records;
}
} // namespace

const Vector<float>& shadingTableRecords()
{
    static const auto records = makeRecords();
    return records;
}
} // namespace EACPModels
