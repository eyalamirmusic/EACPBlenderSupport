#pragma once

#include <eacp/Core/Maths/Mat4.h>
#include <eacp/Core/Utils/Containers.h>
#include <eacp/Core/Utils/FilePath.h>

namespace BlenderSupport
{
using eacp::Array;
using eacp::FilePath;
using eacp::makeOwned;
using eacp::OwningPointer;
using eacp::Span;
using eacp::Vector;

using eacp::Maths::cross;
using eacp::Maths::length;
using eacp::Maths::lerp;
using eacp::Maths::Mat4;
using eacp::Maths::max;
using eacp::Maths::min;
using eacp::Maths::normalize;
using eacp::Maths::Quat;
using eacp::Maths::slerp;
using eacp::Maths::transformPoint;
using eacp::Maths::TRS;
using eacp::Maths::Vec2;
using eacp::Maths::Vec3;
using eacp::Maths::Vec4;
} // namespace BlenderSupport
