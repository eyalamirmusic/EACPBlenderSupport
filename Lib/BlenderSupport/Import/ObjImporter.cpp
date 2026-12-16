#include "ObjImporter.h"
#include "ImageDecode.h"

#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Strings.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace BlenderSupport
{
namespace Files = eacp::Files;
namespace Strings = eacp::Strings;

namespace
{
using Tokens = Vector<std::string_view>;

Tokens tokenise(std::string_view line)
{
    auto tokens = Tokens {};
    auto start = std::string_view::npos;

    for (std::size_t i = 0; i <= line.size(); ++i)
    {
        auto isSpace = i == line.size() || line[i] == ' ' || line[i] == '\t';

        if (isSpace && start != std::string_view::npos)
        {
            tokens.add(line.substr(start, i - start));
            start = std::string_view::npos;
        }
        else if (!isSpace && start == std::string_view::npos)
        {
            start = i;
        }
    }

    return tokens;
}

// Each line without its comment and trailing carriage return, numbered from 1.
template <typename Visitor>
void forEachLine(std::string_view text, Visitor&& visit)
{
    auto number = 0;

    while (!text.empty())
    {
        auto end = text.find('\n');
        auto line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view {}
                                             : text.substr(end + 1);
        ++number;

        line = line.substr(0, line.find('#'));

        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);

        if (!visit(number, tokenise(line)))
            return;
    }
}

std::optional<float> number(const Tokens& tokens, int index)
{
    if (index >= tokens.size())
        return std::nullopt;

    return Strings::tryParseFloat(tokens[index]);
}

float numberOr(const Tokens& tokens, int index, float fallback)
{
    return number(tokens, index).value_or(fallback);
}

Vec3 vec3(const Tokens& tokens, int first, float fallback = 0.f)
{
    return {numberOr(tokens, first, fallback),
            numberOr(tokens, first + 1, fallback),
            numberOr(tokens, first + 2, fallback)};
}

Vec4 withAlpha(const Vec3& colour, float alpha)
{
    return {colour.x, colour.y, colour.z, alpha};
}

std::string restOfLine(const Tokens& tokens, int first)
{
    auto parts = Vector<std::string> {};

    for (int i = first; i < tokens.size(); ++i)
        parts.add(std::string {tokens[i]});

    return Strings::join(parts, " ");
}

// Blender's OBJ exporter writes specular exponent (1 - roughness)^2 * 1000.
float roughnessFromExponent(float exponent)
{
    return 1.f - std::sqrt(std::clamp(exponent, 0.f, 1000.f) / 1000.f);
}

struct Corner
{
    int position = -1;
    int uv = -1;
    int normal = -1;

    auto key() const { return std::tuple {position, uv, normal}; }
};

using Triangle = Array<Corner, 3>;

struct Batch
{
    int material = -1;
    Vector<Triangle> triangles;
};

struct ObjObject
{
    std::string name;
    Vector<Batch> batches;

    Batch& batchFor(int material)
    {
        for (auto& batch: batches)
            if (batch.material == material)
                return batch;

        auto& added = batches.create();
        added.material = material;
        return added;
    }
};

struct MtlState
{
    bool hasExplicitRoughness = false;
};

class ObjParser
{
public:
    explicit ObjParser(const FilePath& directoryToUse)
        : directory(directoryToUse)
    {
        objects.create().name = "Mesh";
    }

    std::string parse(std::string_view text)
    {
        auto error = std::string {};

        forEachLine(text,
                    [&](int line, const Tokens& tokens)
                    {
                        error = statement(tokens);

                        if (!error.empty())
                            error = Strings::format("line {}: {}", line, error);

                        return error.empty();
                    });

        if (error.empty() && !hasFaces())
            error = "The file has no faces";

        return error;
    }

    Model build()
    {
        for (const auto& object: objects)
            addMesh(object);

        model.scenes.create().name = "Scene";

        for (int node = 0; node < model.nodes.size(); ++node)
            model.scenes[0].roots.add(node);

        model.defaultScene = 0;

        if (skippedStatements > 0)
            model.warnings.add(Strings::format(
                "Skipped {} point, line or curve statements", skippedStatements));

        return std::move(model);
    }

private:
    std::string statement(const Tokens& tokens)
    {
        if (tokens.empty())
            return {};

        auto keyword = tokens[0];

        if (keyword == "v")
        {
            positions.add(vec3(tokens, 1));
            colours.add(tokens.size() >= 7 ? withAlpha(vec3(tokens, 4, 1.f), 1.f)
                                           : Vec4 {1, 1, 1, 1});
        }
        else if (keyword == "vt")
        {
            uvs.add({numberOr(tokens, 1, 0.f), 1.f - numberOr(tokens, 2, 0.f)});
        }
        else if (keyword == "vn")
        {
            normals.add(vec3(tokens, 1));
        }
        else if (keyword == "f")
        {
            return face(tokens);
        }
        else if (keyword == "o")
        {
            startObject(restOfLine(tokens, 1));
        }
        else if (keyword == "usemtl")
        {
            currentMaterial = materialNamed(restOfLine(tokens, 1));
        }
        else if (keyword == "mtllib")
        {
            loadMaterialLibrary(restOfLine(tokens, 1));
        }
        else if (keyword == "l" || keyword == "p" || keyword == "curv"
                 || keyword == "surf")
        {
            ++skippedStatements;
        }

        return {};
    }

    void startObject(const std::string& name)
    {
        if (objects.back().batches.empty())
            objects.back().name = name;
        else
            objects.create().name = name;
    }

    static std::optional<int> resolve(std::string_view text, int count)
    {
        if (text.empty())
            return -1;

        auto index = Strings::tryParseInt(text);

        if (!index || *index == 0)
            return std::nullopt;

        auto resolved = *index > 0 ? *index - 1 : count + *index;

        if (resolved < 0 || resolved >= count)
            return std::nullopt;

        return resolved;
    }

    std::optional<Corner> corner(std::string_view text) const
    {
        auto parts = Strings::split(text, '/');

        if (parts.empty() || parts.size() > 3 || parts[0].empty())
            return std::nullopt;

        auto position = resolve(parts[0], positions.size());
        auto uv = resolve(parts.size() > 1 ? parts[1] : "", uvs.size());
        auto normal = resolve(parts.size() > 2 ? parts[2] : "", normals.size());

        if (!position || !uv || !normal)
            return std::nullopt;

        return Corner {*position, *uv, *normal};
    }

    std::string face(const Tokens& tokens)
    {
        if (tokens.size() < 4)
            return "A face needs at least three corners";

        auto corners = Vector<Corner> {};

        for (int i = 1; i < tokens.size(); ++i)
        {
            auto parsed = corner(tokens[i]);

            if (!parsed)
                return Strings::format(
                    "Face corner '{}' is out of range or malformed", tokens[i]);

            corners.add(*parsed);
        }

        auto& batch = objects.back().batchFor(currentMaterial);

        for (int i = 2; i < corners.size(); ++i)
            batch.triangles.add(Triangle {corners[0], corners[i - 1], corners[i]});

        return {};
    }

    bool hasFaces() const
    {
        for (const auto& object: objects)
            for (const auto& batch: object.batches)
                if (!batch.triangles.empty())
                    return true;

        return false;
    }

    int materialNamed(const std::string& name)
    {
        auto found = materialIndices.find(name);

        if (found != materialIndices.end())
            return found->second;

        model.warnings.add(Strings::format("Material '{}' is not defined", name));
        return addMaterial(name);
    }

    int addMaterial(const std::string& name)
    {
        auto material = Material {};
        material.name = name;
        material.metallicFactor = 0.f;
        material.roughnessFactor = 0.5f;
        model.materials.add(material);
        mtlStates.create();

        auto index = model.materials.size() - 1;
        materialIndices[name] = index;
        return index;
    }

    int defaultMaterial()
    {
        if (auto found = materialIndices.find(""); found != materialIndices.end())
            return found->second;

        auto index = addMaterial("");
        model.materials[index].name = "Default";
        return index;
    }

    void loadMaterialLibrary(const std::string& name)
    {
        auto path = directory / name;

        if (!Files::isFile(path))
        {
            model.warnings.add(
                Strings::format("Material library '{}' was not found", name));
            return;
        }

        auto current = -1;
        auto library = Files::readFile(path);
        auto libraryDirectory = path.parentDirectory();

        forEachLine(library,
                    [&](int, const Tokens& tokens)
                    {
                        if (tokens.empty())
                            return true;

                        if (tokens[0] == "newmtl")
                            current = addMaterial(restOfLine(tokens, 1));
                        else if (current >= 0)
                            materialStatement(current, tokens, libraryDirectory);

                        return true;
                    });
    }

    void materialStatement(int index,
                           const Tokens& tokens,
                           const FilePath& libraryDirectory)
    {
        auto& material = model.materials[index];
        auto keyword = tokens[0];

        if (keyword == "Kd")
        {
            auto colour = vec3(tokens, 1, 1.f);
            material.baseColourFactor =
                withAlpha(colour, material.baseColourFactor.w);
        }
        else if (keyword == "d")
        {
            material.baseColourFactor.w = numberOr(tokens, 1, 1.f);
        }
        else if (keyword == "Tr")
        {
            material.baseColourFactor.w = 1.f - numberOr(tokens, 1, 0.f);
        }
        else if (keyword == "Ke")
        {
            material.emissiveFactor = vec3(tokens, 1);
        }
        else if (keyword == "Ns" && !mtlStates[index].hasExplicitRoughness)
        {
            material.roughnessFactor =
                roughnessFromExponent(numberOr(tokens, 1, 0.f));
        }
        else if (keyword == "Pr")
        {
            material.roughnessFactor = numberOr(tokens, 1, 0.5f);
            mtlStates[index].hasExplicitRoughness = true;
        }
        else if (keyword == "Pm")
        {
            material.metallicFactor = numberOr(tokens, 1, 0.f);
        }
        else if (keyword == "map_Kd" && tokens.size() > 1)
        {
            material.baseColourTexture =
                colourTexture(libraryDirectory / std::string {tokens.back()});
        }

        if (material.baseColourFactor.w < 1.f)
            material.alphaMode = AlphaMode::Blend;
    }

    TextureSlot colourTexture(const FilePath& imagePath)
    {
        auto slot = TextureSlot {};
        slot.srgb = true;

        auto image = loadImage(imagePath);

        if (image < 0)
            return slot;

        if (model.samplers.empty())
            model.samplers.create();

        auto& texture = model.textures.create();
        texture.imageIndex = image;
        texture.samplerIndex = 0;
        slot.textureIndex = model.textures.size() - 1;
        return slot;
    }

    int loadImage(const FilePath& path)
    {
        if (auto found = imageIndices.find(path.str()); found != imageIndices.end())
            return found->second;

        auto decoded = std::optional<ImageData> {};

        if (Files::isFile(path))
        {
            auto bytes = Files::readFile(path);
            decoded = decodeRgba8(Strings::asBytes(bytes));
        }

        if (!decoded)
        {
            model.warnings.add(
                Strings::format("Could not load texture {}", path.fileName()));
            imageIndices[path.str()] = -1;
            return -1;
        }

        decoded->name = path.fileName();
        model.images.add(std::move(*decoded));
        auto index = model.images.size() - 1;
        imageIndices[path.str()] = index;
        return index;
    }

    static Vec3 faceNormal(const Vec3& a, const Vec3& b, const Vec3& c)
    {
        auto normal = cross(b - a, c - a);
        auto size = length(normal);
        return size > 0.f ? normal / size : Vec3 {0.f, 1.f, 0.f};
    }

    Vertex vertexFor(const Corner& corner, const Vec3& flatNormal) const
    {
        auto vertex = Vertex {};
        vertex.position = positions[corner.position];
        vertex.colour = colours[corner.position];
        vertex.normal = corner.normal >= 0 ? normals[corner.normal] : flatNormal;

        if (corner.uv >= 0)
            vertex.uv0 = uvs[corner.uv];

        return vertex;
    }

    Primitive primitiveFor(const Batch& batch)
    {
        auto primitive = Primitive {};
        primitive.materialIndex =
            batch.material >= 0 ? batch.material : defaultMaterial();

        auto shared = std::map<std::tuple<int, int, int>, std::uint32_t> {};

        auto addVertex = [&](const Vertex& vertex)
        {
            primitive.vertices.add(vertex);
            primitive.bounds.include(vertex.position);
            return static_cast<std::uint32_t>(primitive.vertices.size() - 1);
        };

        for (const auto& triangle: batch.triangles)
        {
            auto flat = faceNormal(positions[triangle[0].position],
                                   positions[triangle[1].position],
                                   positions[triangle[2].position]);

            for (const auto& corner: triangle)
            {
                if (corner.normal < 0)
                {
                    primitive.indices.add(addVertex(vertexFor(corner, flat)));
                    continue;
                }

                auto found = shared.find(corner.key());

                if (found == shared.end())
                    found = shared
                                .emplace(corner.key(),
                                         addVertex(vertexFor(corner, flat)))
                                .first;

                primitive.indices.add(found->second);
            }
        }

        return primitive;
    }

    void addMesh(const ObjObject& object)
    {
        auto mesh = Mesh {};
        mesh.name = object.name.empty() ? "Mesh" : object.name;

        for (const auto& batch: object.batches)
        {
            if (batch.triangles.empty())
                continue;

            auto primitive = primitiveFor(batch);
            mesh.bounds.include(primitive.bounds);
            mesh.primitives.add(std::move(primitive));
        }

        if (mesh.primitives.empty())
            return;

        model.bounds.include(mesh.bounds);

        auto& node = model.nodes.create();
        node.name = mesh.name;
        node.meshIndex = model.meshes.size();
        model.meshes.add(std::move(mesh));
    }

    FilePath directory;
    Vector<Vec3> positions;
    Vector<Vec4> colours;
    Vector<Vec2> uvs;
    Vector<Vec3> normals;
    Vector<ObjObject> objects;
    int currentMaterial = -1;
    int skippedStatements = 0;
    Model model;
    Vector<MtlState> mtlStates;
    std::map<std::string, int> materialIndices;
    std::map<std::string, int> imageIndices;
};
} // namespace

ImportResult importObjText(std::string_view text, const FilePath& directory)
{
    auto parser = ObjParser {directory};
    auto result = ImportResult {};
    result.error = parser.parse(text);

    if (result.error.empty())
        result.model = parser.build();

    return result;
}

ImportResult importObj(const FilePath& file)
{
    if (!Files::isFile(file))
    {
        auto result = ImportResult {};
        result.error = Strings::format("Cannot read {}", file.str());
        return result;
    }

    return importObjText(Files::readFile(file), file.parentDirectory());
}
} // namespace BlenderSupport
