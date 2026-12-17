#pragma once

#include "Animation.h"
#include "Camera.h"
#include "Collision.h"
#include "LevelOfDetail.h"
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
    Vector<Mesh> meshes;
    Vector<Material> materials;
    Vector<TextureRef> textures;
    Vector<ImageData> images;
    Vector<Sampler> samplers;
    Vector<Node> nodes;
    Vector<Scene> scenes;
    int defaultScene = -1;
    Vector<Skin> skins;
    Vector<Animation> animations;
    Vector<Camera> cameras;
    Vector<Light> lights;
    Vector<LevelOfDetailChain> levelOfDetailChains;
    Bounds bounds;
    Vector<std::string> warnings;

    // The asset's extras (blenderVersion, from export_gltf.py), and the
    // nodes whose `collision` extra made them collision volumes.
    Extras extras;
    Vector<CollisionVolume> collisionVolumes;
};
} // namespace BlenderSupport
