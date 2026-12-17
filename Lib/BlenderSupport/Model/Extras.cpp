#include "Extras.h"

namespace BlenderSupport
{
bool Extras::empty() const
{
    return json.isNull() || (json.isObject() && json.asObject().empty());
}

bool Extras::contains(std::string_view key) const
{
    return find(key) != nullptr;
}

const Miro::Json::Value* Extras::find(std::string_view key) const
{
    if (!json.isObject())
        return nullptr;

    return Miro::Json::find(json.asObject(), key);
}

std::optional<std::string> Extras::getString(std::string_view key) const
{
    auto* value = find(key);

    if (value == nullptr || !value->isString())
        return std::nullopt;

    return value->asString();
}

std::optional<double> Extras::getNumber(std::string_view key) const
{
    auto* value = find(key);

    if (value == nullptr || !value->isNumber())
        return std::nullopt;

    return value->asNumber();
}

std::optional<bool> Extras::getBool(std::string_view key) const
{
    auto* value = find(key);

    if (value != nullptr && value->isBool())
        return value->asBool();

    if (value != nullptr && value->isNumber())
        return value->asNumber() != 0.0;

    return std::nullopt;
}

std::optional<Vector<double>> Extras::getNumbers(std::string_view key) const
{
    auto* value = find(key);

    if (value == nullptr || !value->isArray())
        return std::nullopt;

    auto numbers = Vector<double> {};

    for (const auto& element: value->asArray())
    {
        if (!element.isNumber())
            return std::nullopt;

        numbers.add(element.asNumber());
    }

    return numbers;
}

std::optional<Vec3> Extras::getVec3(std::string_view key) const
{
    auto numbers = getNumbers(key);

    if (!numbers || numbers->size() != 3)
        return std::nullopt;

    const auto& n = *numbers;
    return Vec3 {static_cast<float>(n[0]),
                 static_cast<float>(n[1]),
                 static_cast<float>(n[2])};
}

Extras parseExtras(std::string_view json)
{
    return {Miro::Json::getParsedValue(json)};
}
} // namespace BlenderSupport
