#pragma once

#include "../Model/Mesh.h"

#include <mikktspace.h>

namespace BlenderSupport::Detail
{
// MikkTSpace outputs one tangent per corner. Sharing the original vertex
// immediately would lose discontinuities across mirrored UV seams.
struct Tangents
{
    using Context = const SMikkTSpaceContext*;
    const Primitive& primitive;
    int uv;
    eacp::Vector<eacp::Maths::Vec4> corners;

    static Tangents& get(Context context)
    {
        return *static_cast<Tangents*>(context->m_pUserData);
    }

    const Vertex& vertex(int face, int corner) const
    {
        return primitive.vertices[primitive.indices[3 * face + corner]];
    }

    bool generate()
    {
        corners.resize(primitive.indices.size());
        SMikkTSpaceInterface api {};
        api.m_getNumFaces = [](Context c)
        { return get(c).primitive.indices.size() / 3; };
        api.m_getNumVerticesOfFace = [](Context, int) { return 3; };
        api.m_getPosition = [](Context c, float* out, int f, int i)
        {
            auto p = get(c).vertex(f, i).position;
            out[0] = p.x;
            out[1] = p.y;
            out[2] = p.z;
        };
        api.m_getNormal = [](Context c, float* out, int f, int i)
        {
            auto n = get(c).vertex(f, i).normal;
            out[0] = n.x;
            out[1] = n.y;
            out[2] = n.z;
        };
        api.m_getTexCoord = [](Context c, float* out, int f, int i)
        {
            auto& v = get(c).vertex(f, i);
            auto coords = get(c).uv == 0 ? v.uv0 : v.uv1;
            out[0] = coords.x;
            out[1] = coords.y;
        };
        api.m_setTSpaceBasic =
            [](Context c, const float* t, float sign, int f, int i)
        { get(c).corners[3 * f + i] = {t[0], t[1], t[2], sign}; };
        SMikkTSpaceContext context {&api, this};
        return genTangSpaceDefault(&context) != 0;
    }
};
} // namespace BlenderSupport::Detail
