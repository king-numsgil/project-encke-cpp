#pragma once

// What every physics source shares of Jolt: its core headers, the object
// layers, and the conversions between its types and ours. Only the sources in
// src/physics may include it, and each must be listed in CMakeLists.txt with
// -ffp-contract=off: Jolt's maths is inline, and clang would fuse it here.

// Jolt.h first: it sets up the configuration every other Jolt header reads.
#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/PhysicsSystem.h>

namespace encke::physics
{
    inline constexpr JPH::ObjectLayer kStatic     = 0;   // terrain
    inline constexpr JPH::ObjectLayer kMoving     = 1;
    inline constexpr u32              kLayerCount = 2;

    // A static body's user data when it is a StaticCollider, not ground.
    inline constexpr u64 kStaticProp = 1;

    inline JPH::RVec3 to_jolt(f64vec3 const& v)
    {
        return JPH::RVec3{v.x, v.y, v.z};
    }

    inline JPH::Quat to_jolt(f64quat const& q)
    {
        return JPH::Quat{static_cast<f32>(q.x), static_cast<f32>(q.y), static_cast<f32>(q.z),
                         static_cast<f32>(q.w)}.Normalized();
    }

    inline f64vec3 from_jolt(JPH::RVec3Arg v)
    {
        return f64vec3{v.GetX(), v.GetY(), v.GetZ()};
    }

    inline f64quat from_jolt(JPH::QuatArg q)
    {
        return glm::normalize(f64quat{q.GetW(), q.GetX(), q.GetY(), q.GetZ()});
    }

    inline JPH::Vec3 to_jolt_vector(f64vec3 const& v)
    {
        return JPH::Vec3{static_cast<f32>(v.x), static_cast<f32>(v.y), static_cast<f32>(v.z)};
    }

    inline f64vec3 from_jolt_vector(JPH::Vec3Arg v)
    {
        return f64vec3{v.GetX(), v.GetY(), v.GetZ()};
    }
}
