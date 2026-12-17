#include "../LevelOfDetail/LevelsOfDetail.h"
#include "GltfInternal.h"

#include <Miro/Json.h>

#include <string_view>

namespace BlenderSupport::Detail
{
namespace Json = Miro::Json;

namespace
{
constexpr auto lodExtensionName = std::string_view("MSFT_lod");
constexpr auto screenCoverageName = std::string_view("MSFT_screencoverage");

const char* findLodExtensionData(const cgltf_node& node)
{
    for (const auto& extension: Span(node.extensions, node.extensions_count))
    {
        if (extension.name && extension.data && extension.name == lodExtensionName)
            return extension.data;
    }

    return nullptr;
}

const Json::Array* findArray(const Json::Value& object, std::string_view key)
{
    if (!object.isObject())
        return nullptr;

    const auto* value = Json::find(object.asObject(), key);
    return value && value->isArray() ? &value->asArray() : nullptr;
}

std::string readLevelNodes(const Json::Value& extension,
                           int nodeIndex,
                           const Model& model,
                           LevelOfDetailChain& chain)
{
    const auto* ids = findArray(extension, "ids");

    if (!ids)
        return "Invalid MSFT_lod ids";

    for (const auto& id: *ids)
    {
        if (!id.isInteger())
            return "Invalid MSFT_lod ids";

        auto levelNode = id.asInteger();

        if (levelNode < 0 || levelNode >= model.nodes.size()
            || levelNode == nodeIndex)
            return "Invalid MSFT_lod node";

        auto index = static_cast<int>(levelNode);
        chain.levels.add(DetailLevel {index, model.nodes[index].meshIndex});
    }

    return {};
}

void readScreenCoverages(const cgltf_node& source,
                         LevelOfDetailChain& chain,
                         Model& model)
{
    if (!source.extras.data)
        return;

    auto extras = Json::getParsedValue(source.extras.data);
    const auto* coverages = findArray(extras, screenCoverageName);

    if (!coverages)
        return;

    if (coverages->size() != chain.levels.size())
    {
        model.warnings.add(
            "Ignored MSFT_screencoverage: one value per level expected");
        return;
    }

    for (int i = 0; i < chain.levels.size(); ++i)
    {
        const auto& coverage = (*coverages)[i];

        if (coverage.isNumber())
            chain.levels[i].screenCoverage = static_cast<float>(coverage.asNumber());
    }
}
} // namespace

std::string importLevelsOfDetail(const cgltf_data& data, Model& model)
{
    for (int nodeIndex = 0; nodeIndex < model.nodes.size(); ++nodeIndex)
    {
        const auto& source = data.nodes[nodeIndex];
        const auto* extensionData = findLodExtensionData(source);

        if (!extensionData)
            continue;

        auto chain = LevelOfDetailChain {};
        chain.nodeIndex = nodeIndex;
        chain.levels.add(DetailLevel {nodeIndex, model.nodes[nodeIndex].meshIndex});

        auto extension = Json::getParsedValue(extensionData);

        if (auto error = readLevelNodes(extension, nodeIndex, model, chain);
            !error.empty())
            return error;

        readScreenCoverages(source, chain, model);
        model.levelOfDetailChains.add(std::move(chain));
    }

    measureDetailShares(model);
    return {};
}
} // namespace BlenderSupport::Detail
