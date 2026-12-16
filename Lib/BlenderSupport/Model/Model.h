#pragma once

#include "Animation.h"
#include "Camera.h"
#include "Light.h"
#include "Material.h"
#include "Mesh.h"
#include "Node.h"
#include "Skin.h"
#include "Texture.h"

namespace BlenderSupport
{
struct Model
{
    eacp::Vector<Mesh> meshes;
    eacp::Vector<Material> materials;
    eacp::Vector<TextureRef> textures;
    eacp::Vector<ImageData> images;
    eacp::Vector<Sampler> samplers;
    eacp::Vector<Node> nodes;
    eacp::Vector<Scene> scenes;
    int defaultScene = -1;
    eacp::Vector<Skin> skins;
    eacp::Vector<Animation> animations;
    eacp::Vector<Camera> cameras;
    eacp::Vector<Light> lights;
    Bounds bounds;
    eacp::Vector<std::string> warnings;
};
} // namespace BlenderSupport
