#include "core/pch.hpp"

#include "render/gltf.hpp"

#include "core/log.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>
#include <simdjson.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <utility>

namespace encke
{
    struct GltfImages
    {
        // Where one image's encoded data is: the bytes, copied out of the
        // asset, or a file path. Neither when it cannot be loaded.
        struct Source
        {
            vector<byte> bytes;
            string       path;
        };

        vector<Source> sources;   // by image index
    };

    namespace
    {
        namespace fs = std::filesystem;

        // What a node's extras say that the loader keeps.
        struct NodeExtras
        {
            bool      moving = false;   // a `joint`: a part that turns or slides
            optional<NodeJoint> joint;  // that, with its `axis`
            NodeShape shape;            // a `physics` shape, never drawn
            optional<DomeScreen> dome;  // a `"screen": "seat_dome"`
            string screen;              // what `screen` names
            string asset;               // what `asset` names
        };

        // Two numbers of an extras array, or nullopt.
        optional<f64vec2> read_pair(simdjson::dom::object const& extras, char const* key)
        {
            simdjson::dom::array array;
            if (extras[key].get(array) != simdjson::SUCCESS || array.size() != 2)
            {
                return nullopt;
            }
            f64vec2 pair{0.0};
            glm::length_t index = 0;
            for (simdjson::dom::element const value : array)
            {
                if (value.get(pair[index++]) != simdjson::SUCCESS)
                {
                    return nullopt;
                }
            }
            return pair;
        }

        // A view dome's angular extent: `fov_deg` across and `el_deg`, its
        // bottom and top elevations, in degrees.
        void read_dome(simdjson::dom::object const& extras, std::size_t index, NodeExtras& out)
        {
            std::string_view screen;
            if (extras["screen"].get(screen) != simdjson::SUCCESS || screen != "seat_dome")
            {
                return;
            }
            optional<f64vec2> const fov       = read_pair(extras, "fov_deg");
            optional<f64vec2> const elevation = read_pair(extras, "el_deg");
            if (!fov.has_value() || !elevation.has_value() || fov->x <= 0.0 || fov->x >= 180.0 ||
                elevation->x >= elevation->y)
            {
                log::warn("gltf: node %zu is a dome screen without a usable fov_deg and el_deg; drawn plain", index);
                return;
            }
            constexpr f64 kRadians = 3.14159265358979323846 / 180.0;
            out.dome = DomeScreen{
                .azimuth        = 0.5 * fov->x * kRadians,
                .elevation_low  = elevation->x * kRadians,
                .elevation_high = elevation->y * kRadians,
            };
        }

        // A `joint` of a kind that is known, about or along an `axis` such as "-Y".
        // One without is a moving part all the same, that nothing can move.
        optional<NodeJoint> read_joint(simdjson::dom::object const& extras)
        {
            std::string_view kind;
            std::string_view axis;
            if (extras["joint"].get(kind) != simdjson::SUCCESS || extras["axis"].get(axis) != simdjson::SUCCESS ||
                (kind != "hinge" && kind != "slide") || axis.size() != 2 || (axis[0] != '+' && axis[0] != '-') ||
                axis[1] < 'X' || axis[1] > 'Z')
            {
                return nullopt;
            }
            f64vec3 along{0.0};
            along[static_cast<glm::length_t>(axis[1] - 'X')] = axis[0] == '+' ? 1.0 : -1.0;
            return NodeJoint{.slides = kind == "slide", .axis = along};
        }

        // Reads the extras of every node that has them, by node index.
        // `user` is a vector<NodeExtras>, grown to the nodes as they are met.
        void read_node_extras(simdjson::dom::object* extras, std::size_t index, fastgltf::Category category,
                              void* user)
        {
            if (extras == nullptr || category != fastgltf::Category::Nodes)
            {
                return;
            }
            vector<NodeExtras>& all = *static_cast<vector<NodeExtras>*>(user);
            if (index >= all.size())
            {
                all.resize(index + 1);
            }
            NodeExtras& out = all[index];

            simdjson::dom::element joint;
            out.moving = (*extras)["joint"].get(joint) == simdjson::SUCCESS;
            out.joint  = read_joint(*extras);
            read_dome(*extras, index, out);

            std::string_view screen;
            if ((*extras)["screen"].get(screen) == simdjson::SUCCESS)
            {
                out.screen = string{screen};
            }

            std::string_view asset;
            if ((*extras)["asset"].get(asset) == simdjson::SUCCESS)
            {
                out.asset = string{asset};
            }

            std::string_view physics;
            if ((*extras)["physics"].get(physics) != simdjson::SUCCESS)
            {
                return;
            }
            if (physics == "convex_hull")
            {
                out.shape.kind = NodeShape::Kind::ConvexHull;
            }
            else if (physics == "box")
            {
                simdjson::dom::array half;
                if ((*extras)["half_extents"].get(half) != simdjson::SUCCESS || half.size() != 3)
                {
                    log::warn("gltf: node %zu is a box without three half extents; not a shape", index);
                    return;
                }
                size_t axis = 0;
                for (simdjson::dom::element const value : half)
                {
                    f64 extent = 0.0;
                    if (value.get(extent) != simdjson::SUCCESS)
                    {
                        log::warn("gltf: node %zu has a half extent that is not a number; not a shape", index);
                        return;
                    }
                    out.shape.half_extents[static_cast<glm::length_t>(axis++)] = extent;
                }
                out.shape.kind = NodeShape::Kind::Box;
            }
            else
            {
                log::warn("gltf: node %zu has physics \"%.*s\", which is not known; drawn", index,
                          static_cast<int>(physics.size()), physics.data());
            }
        }

        // Whether a buffer view lies inside a buffer the file has. Loading
        // does not promise to check a file's indices, offsets or counts
        // (fastgltf::validate checks some, and refuses files this loader
        // takes), so everything read through one is checked here first: a
        // model is a mod's to ship, and a bad one must fail to load, not
        // write past a vector.
        bool view_in_buffer(fastgltf::Asset const& asset, size_t view_index)
        {
            if (view_index >= asset.bufferViews.size())
            {
                return false;
            }
            fastgltf::BufferView const& view = asset.bufferViews[view_index];
            if (view.bufferIndex >= asset.buffers.size())
            {
                return false;
            }
            size_t const length = asset.buffers[view.bufferIndex].byteLength;
            return view.byteOffset <= length && view.byteLength <= length - view.byteOffset;
        }

        // The accessor at `index`, if it is of `type`, holds `count` elements
        // (any number for nullopt) and all of them lie inside its buffer.
        // Null otherwise, logged as `what`. Sparse accessors are refused:
        // their own indices would need the same checks, and no exporter in
        // use writes them.
        fastgltf::Accessor const* checked_accessor(fastgltf::Asset const& asset, size_t index,
                                                   fastgltf::AccessorType type, optional<size_t> count,
                                                   char const* what)
        {
            if (index >= asset.accessors.size())
            {
                log::error("gltf: %s names accessor %zu, which the file does not have", what, index);
                return nullptr;
            }
            fastgltf::Accessor const& accessor = asset.accessors[index];
            if (accessor.type != type)
            {
                log::error("gltf: %s is not of the type it must be", what);
                return nullptr;
            }
            if (count.has_value() && accessor.count != *count)
            {
                log::error("gltf: %s has %zu elements where %zu are needed", what, accessor.count, *count);
                return nullptr;
            }
            if (accessor.sparse.has_value())
            {
                log::error("gltf: %s is a sparse accessor, which is not supported", what);
                return nullptr;
            }
            if (!accessor.bufferViewIndex.has_value() || accessor.count == 0)
            {
                return &accessor;   // read as zeros, or not at all
            }
            if (!view_in_buffer(asset, *accessor.bufferViewIndex))
            {
                log::error("gltf: %s is in a buffer view outside the file's buffers", what);
                return nullptr;
            }
            fastgltf::BufferView const& view    = asset.bufferViews[*accessor.bufferViewIndex];
            size_t const                element = fastgltf::getElementByteSize(accessor.type, accessor.componentType);
            size_t const                stride  = view.byteStride.has_value() ? *view.byteStride : element;
            // Without multiplying, which a count out of a file can overflow.
            bool const inside = element > 0 && stride > 0 && accessor.byteOffset <= view.byteLength &&
                                element <= view.byteLength - accessor.byteOffset &&
                                accessor.count - 1 <= (view.byteLength - accessor.byteOffset - element) / stride;
            if (!inside)
            {
                log::error("gltf: %s reaches past the end of its buffer view", what);
                return nullptr;
            }
            return &accessor;
        }

        GltfImages locate_images(fastgltf::Asset const& asset, fs::path const& directory)
        {
            GltfImages images;
            images.sources.resize(asset.images.size());

            for (size_t index = 0; index < asset.images.size(); ++index)
            {
                GltfImages::Source& source = images.sources[index];

                auto copy = [&](span<byte const> bytes) {
                    source.bytes.assign(bytes.begin(), bytes.end());
                };

                std::visit(
                    fastgltf::visitor{
                        [&](fastgltf::sources::BufferView const& view) {
                            if (!view_in_buffer(asset, view.bufferViewIndex))
                            {
                                log::error("gltf image %zu: its buffer view is outside the file's buffers", index);
                                return;
                            }
                            auto const bytes =
                                fastgltf::DefaultBufferDataAdapter{}(asset, view.bufferViewIndex);
                            copy(span<byte const>{bytes.data(), bytes.size()});
                        },
                        [&](fastgltf::sources::Array const& array) {
                            copy(span<byte const>{array.bytes.data(), array.bytes.size()});
                        },
                        [&](fastgltf::sources::URI const& uri) {
                            if (!uri.uri.isLocalPath() || uri.fileByteOffset != 0)
                            {
                                log::error("gltf image %zu: only whole local image files are "
                                           "supported", index);
                                return;
                            }
                            source.path =
                                (directory / uri.uri.fspath()).lexically_normal().generic_string();
                        },
                        [&](auto const&) {
                            log::error("gltf image %zu: unsupported image source", index);
                        },
                    },
                    asset.images[index].data);
            }

            return images;
        }

        // The image a texture info points at. Nullopt, logged, when it has
        // no core image; absent infos are nullopt silently. `last_uv` is the
        // highest texture coordinate set this map may use.
        template<class OptionalInfo>
        optional<u32> image_of(fastgltf::Asset const& asset, OptionalInfo const& info, size_t last_uv = 0)
        {
            if (!info.has_value())
            {
                return nullopt;
            }

            if (info->texCoordIndex > last_uv)
            {
                log::warn("gltf: texture %zu uses TEXCOORD_%zu; read with TEXCOORD_0, as every map is "
                          "but occlusion, which may use TEXCOORD_1",
                          info->textureIndex, info->texCoordIndex);
            }

            if (info->textureIndex >= asset.textures.size())
            {
                log::warn("gltf: a material names texture %zu, which the file does not have; left out",
                          info->textureIndex);
                return nullopt;
            }
            fastgltf::Texture const& texture = asset.textures[info->textureIndex];
            if (!texture.imageIndex.has_value())
            {
                log::warn("gltf: texture %zu has no core image", info->textureIndex);
                return nullopt;
            }
            if (*texture.imageIndex >= asset.images.size())
            {
                log::warn("gltf: texture %zu names image %zu, which the file does not have; left out",
                          info->textureIndex, *texture.imageIndex);
                return nullopt;
            }
            return static_cast<u32>(*texture.imageIndex);
        }

        // glTF keeps occlusion (R) apart from metallic-roughness (G, B),
        // though exporters often point both at one image. Packs them into one
        // ORM image; a missing part reads 1, leaving its factor alone.
        optional<Pixels> pack_orm(Pixels const* occlusion, f32 strength, Pixels const* metal_rough)
        {
            if (occlusion == nullptr && metal_rough == nullptr)
            {
                return nullopt;
            }

            if (occlusion != nullptr && metal_rough != nullptr &&
                (occlusion->width != metal_rough->width || occlusion->height != metal_rough->height))
            {
                log::warn("gltf: occlusion %ux%u and metallic-roughness %ux%u differ; "
                          "occlusion dropped", occlusion->width, occlusion->height,
                          metal_rough->width, metal_rough->height);
                occlusion = nullptr;
            }

            Pixels const& shape = metal_rough != nullptr ? *metal_rough : *occlusion;

            Pixels orm;
            orm.width  = shape.width;
            orm.height = shape.height;
            orm.rgba.resize(shape.rgba.size());

            for (size_t at = 0; at < orm.rgba.size(); at += 4)
            {
                u8 ao = 255;
                if (occlusion != nullptr)
                {
                    // glTF: occlusion = 1 + strength * (sampled - 1).
                    f32 const sampled = static_cast<f32>(occlusion->rgba[at]) / 255.0f;
                    f32 const value   = std::clamp(1.0f + strength * (sampled - 1.0f), 0.0f, 1.0f);
                    ao = static_cast<u8>(std::lround(value * 255.0f));
                }

                orm.rgba[at + 0] = ao;
                orm.rgba[at + 1] = metal_rough != nullptr ? metal_rough->rgba[at + 1] : u8{255};
                orm.rgba[at + 2] = metal_rough != nullptr ? metal_rough->rgba[at + 2] : u8{255};
                orm.rgba[at + 3] = 255;
            }

            return orm;
        }

        GltfMaterial convert_material(fastgltf::Material const& source, fastgltf::Asset const& asset)
        {
            GltfMaterial material;

            fastgltf::PBRData const& pbr = source.pbrData;
            material.base_colour = f32vec3{pbr.baseColorFactor[0], pbr.baseColorFactor[1],
                                           pbr.baseColorFactor[2]};
            material.roughness   = pbr.roughnessFactor;
            material.metallic    = pbr.metallicFactor;
            material.emissive    = f32vec3{source.emissiveFactor[0], source.emissiveFactor[1],
                                           source.emissiveFactor[2]} *
                                   source.emissiveStrength;
            material.name        = string{source.name};

            if (source.alphaMode == fastgltf::AlphaMode::Mask)
            {
                // Texture alpha times the factor against the cutoff. A factor
                // of 0 cuts everything, unless the cutoff is 0 too.
                f32 const factor = pbr.baseColorFactor[3];
                f32 const cutoff = source.alphaCutoff;
                material.cutout  = Cutout{
                    .cutoff       = cutoff <= 0.0f ? 0.0f : (factor > 0.0f ? cutoff / factor : 2.0f),
                    .double_sided = source.doubleSided,
                };
            }
            else if (source.alphaMode != fastgltf::AlphaMode::Opaque)
            {
                log::warn("gltf: material \"%s\" is not opaque; drawn opaque",
                          source.name.c_str());
            }
            if (source.doubleSided && !material.cutout.has_value())
            {
                log::warn("gltf: material \"%s\" is double-sided; drawn back-face culled",
                          source.name.c_str());
            }

            material.albedo          = image_of(asset, pbr.baseColorTexture);
            material.normal          = image_of(asset, source.normalTexture);
            material.emission        = image_of(asset, source.emissiveTexture);
            material.orm.metal_rough = image_of(asset, pbr.metallicRoughnessTexture);
            if (source.occlusionTexture.has_value())
            {
                GltfOrm& occluded = source.occlusionTexture->texCoordIndex == 1 ? material.second_uv_occlusion
                                                                                 : material.orm;
                occluded.occlusion          = image_of(asset, source.occlusionTexture, 1);
                occluded.occlusion_strength = source.occlusionTexture->strength;
            }

            return material;
        }

        f32vec3 any_perpendicular(f32vec3 const& n)
        {
            f32vec3 const axis = std::abs(n.x) < 0.9f ? f32vec3{1.0f, 0.0f, 0.0f}
                                                      : f32vec3{0.0f, 1.0f, 0.0f};
            return glm::normalize(glm::cross(n, axis));
        }

        // Per-vertex tangents from the triangles' UV gradients, averaged
        // where triangles share a vertex. Not MikkTSpace: a normal map baked
        // against MikkTSpace can show faint seams under it, which is the
        // trade for not carrying the library.
        void generate_tangents(vector<Vertex>& vertices, span<u32 const> indices)
        {
            vector<f32vec3> along_u(vertices.size(), f32vec3{0.0f});
            vector<f32vec3> along_v(vertices.size(), f32vec3{0.0f});

            for (size_t at = 0; at + 2 < indices.size(); at += 3)
            {
                u32 const a = indices[at];
                u32 const b = indices[at + 1];
                u32 const c = indices[at + 2];

                f32vec3 const e1 = vertices[b].position - vertices[a].position;
                f32vec3 const e2 = vertices[c].position - vertices[a].position;
                f32vec2 const d1 = vertices[b].uv - vertices[a].uv;
                f32vec2 const d2 = vertices[c].uv - vertices[a].uv;

                f32 const det = d1.x * d2.y - d2.x * d1.y;
                if (std::abs(det) < 1e-12f)
                {
                    continue;
                }

                f32 const     r  = 1.0f / det;
                f32vec3 const du = (e1 * d2.y - e2 * d1.y) * r;   // dP/du
                f32vec3 const dv = (e2 * d1.x - e1 * d2.x) * r;   // dP/dv

                for (u32 const vertex : {a, b, c})
                {
                    along_u[vertex] += du;
                    along_v[vertex] += dv;
                }
            }

            for (size_t index = 0; index < vertices.size(); ++index)
            {
                Vertex&       vertex = vertices[index];
                f32vec3 const n      = vertex.normal;

                f32vec3 t = along_u[index] - n * glm::dot(n, along_u[index]);
                t = glm::length(t) > 1e-8f ? glm::normalize(t) : any_perpendicular(n);

                // cross(n, t) * w must be the top of the image, which is -v.
                f32 const w = glm::dot(glm::cross(n, t), along_v[index]) > 0.0f ? -1.0f : 1.0f;
                vertex.tangent = f32vec4{t, w};
            }
        }

        // Smooth normals, area-weighted, for a primitive that has none.
        void generate_normals(vector<Vertex>& vertices, span<u32 const> indices)
        {
            for (Vertex& vertex : vertices)
            {
                vertex.normal = f32vec3{0.0f};
            }

            for (size_t at = 0; at + 2 < indices.size(); at += 3)
            {
                u32 const     a = indices[at];
                u32 const     b = indices[at + 1];
                u32 const     c = indices[at + 2];
                f32vec3 const face =
                    glm::cross(vertices[b].position - vertices[a].position,
                               vertices[c].position - vertices[a].position);
                vertices[a].normal += face;
                vertices[b].normal += face;
                vertices[c].normal += face;
            }

            for (Vertex& vertex : vertices)
            {
                f32 const length = glm::length(vertex.normal);
                vertex.normal = length > 0.0f ? vertex.normal / length : f32vec3{0.0f, 1.0f, 0.0f};
            }
        }

        f32mat4 to_glm(fastgltf::math::fmat4x4 const& source)
        {
            f32mat4 result{1.0f};
            for (size_t column = 0; column < 4; ++column)
            {
                for (size_t row = 0; row < 4; ++row)
                {
                    result[column][row] = source[column][row];
                }
            }
            return result;
        }

        // A model-space matrix as position, rotation and scale. A mirroring
        // one comes back with a negative x scale, so the rotation is proper;
        // a shearing one is split as if it were not.
        struct Pose
        {
            f64vec3 position{0.0};
            f64quat rotation{1.0, 0.0, 0.0, 0.0};
            f64vec3 scale{1.0};
            bool    mirrored = false;
            bool    sheared  = false;
        };

        Pose decompose(f32mat4 const& matrix)
        {
            // Axes further off square than this are shear, not rounding.
            constexpr f64 kShear = 1.0e-4;

            f64mat3 const linear{f64mat4{matrix}};

            Pose pose;
            pose.position = f64vec3{f64mat4{matrix}[3]};
            pose.scale    = f64vec3{glm::length(linear[0]), glm::length(linear[1]),
                                    glm::length(linear[2])};

            // glTF files hide nodes with a zero scale; such a node has no
            // rotation to speak of.
            if (pose.scale.x <= 0.0 || pose.scale.y <= 0.0 || pose.scale.z <= 0.0)
            {
                return pose;
            }

            f64mat3 axes{linear[0] / pose.scale.x, linear[1] / pose.scale.y,
                         linear[2] / pose.scale.z};
            if (glm::determinant(axes) < 0.0)
            {
                axes[0]       = -axes[0];
                pose.scale.x  = -pose.scale.x;
                pose.mirrored = true;
            }

            pose.sheared  = std::abs(glm::dot(axes[0], axes[1])) > kShear ||
                            std::abs(glm::dot(axes[1], axes[2])) > kShear ||
                            std::abs(glm::dot(axes[2], axes[0])) > kShear;
            pose.rotation = glm::normalize(glm::quat_cast(axes));
            return pose;
        }

        // False only for a malformed primitive; unsupported ones are skipped
        // with a warning and leave `out` empty.
        bool convert_primitive(fastgltf::Asset const& asset, fastgltf::Primitive const& primitive,
                               GltfPrimitive& out)
        {
            if (primitive.type != fastgltf::PrimitiveType::Triangles)
            {
                log::warn("gltf: skipping a primitive of mode %d, not triangles",
                          static_cast<int>(primitive.type));
                return true;
            }

            auto const position = primitive.findAttribute("POSITION");
            if (position == primitive.attributes.cend())
            {
                log::error("gltf: primitive without POSITION");
                return false;
            }

            using fastgltf::AccessorType;

            fastgltf::Accessor const* const checked_positions =
                checked_accessor(asset, position->accessorIndex, AccessorType::Vec3, nullopt, "POSITION");
            if (checked_positions == nullptr)
            {
                return false;
            }
            fastgltf::Accessor const& positions = *checked_positions;
            if (!positions.bufferViewIndex.has_value())
            {
                log::warn("gltf: skipping a primitive whose positions have no buffer view");
                return true;
            }

            out.vertices.assign(positions.count,
                                Vertex{f32vec3{0.0f}, f32vec3{0.0f}, f32vec4{0.0f}, f32vec2{0.0f}});

            fastgltf::iterateAccessorWithIndex<f32vec3>(
                asset, positions, [&](f32vec3 value, size_t index) { out.vertices[index].position = value; });

            // One per vertex, each of them, or it writes past the vertices.
            auto const normal = primitive.findAttribute("NORMAL");
            bool const has_normals = normal != primitive.attributes.cend();
            if (has_normals)
            {
                fastgltf::Accessor const* const normals =
                    checked_accessor(asset, normal->accessorIndex, AccessorType::Vec3, positions.count, "NORMAL");
                if (normals == nullptr)
                {
                    return false;
                }
                fastgltf::iterateAccessorWithIndex<f32vec3>(
                    asset, *normals, [&](f32vec3 value, size_t index) { out.vertices[index].normal = value; });
            }

            auto const uv = primitive.findAttribute("TEXCOORD_0");
            if (uv != primitive.attributes.cend())
            {
                fastgltf::Accessor const* const uvs =
                    checked_accessor(asset, uv->accessorIndex, AccessorType::Vec2, positions.count, "TEXCOORD_0");
                if (uvs == nullptr)
                {
                    return false;
                }
                fastgltf::iterateAccessorWithIndex<f32vec2>(
                    asset, *uvs, [&](f32vec2 value, size_t index) { out.vertices[index].uv = value; });
            }

            auto const tangent = primitive.findAttribute("TANGENT");
            bool const has_tangents = tangent != primitive.attributes.cend() && has_normals;
            if (has_tangents)
            {
                fastgltf::Accessor const* const tangents =
                    checked_accessor(asset, tangent->accessorIndex, AccessorType::Vec4, positions.count, "TANGENT");
                if (tangents == nullptr)
                {
                    return false;
                }
                fastgltf::iterateAccessorWithIndex<f32vec4>(
                    asset, *tangents, [&](f32vec4 value, size_t index) { out.vertices[index].tangent = value; });
            }

            if (primitive.indicesAccessor.has_value())
            {
                fastgltf::Accessor const* const indices =
                    checked_accessor(asset, *primitive.indicesAccessor, AccessorType::Scalar, nullopt, "a primitive's indices");
                if (indices == nullptr)
                {
                    return false;
                }
                out.indices.resize(indices->count);
                fastgltf::iterateAccessorWithIndex<u32>(
                    asset, *indices, [&](u32 value, size_t index) { out.indices[index] = value; });

                // The normals and tangents below, and every draw, index the
                // vertices with these.
                if (std::ranges::any_of(out.indices, [&](u32 index) { return index >= out.vertices.size(); }))
                {
                    log::error("gltf: a primitive's indices name vertices past the %zu it has", out.vertices.size());
                    return false;
                }
            }
            else
            {
                out.indices.resize(out.vertices.size());
                for (size_t index = 0; index < out.indices.size(); ++index)
                {
                    out.indices[index] = static_cast<u32>(index);
                }
            }

            if (!has_normals)
            {
                generate_normals(out.vertices, out.indices);
            }
            if (!has_tangents)
            {
                generate_tangents(out.vertices, out.indices);
            }

            out.min = f32vec3{std::numeric_limits<f32>::max()};
            out.max = f32vec3{std::numeric_limits<f32>::lowest()};
            for (Vertex const& vertex : out.vertices)
            {
                out.min = glm::min(out.min, vertex.position);
                out.max = glm::max(out.max, vertex.position);
            }

            return true;
        }

        // TEXCOORD_1 into `out.second_uvs`; where the primitive has none, the
        // first set, logged, so there is always one per vertex.
        void read_second_uvs(fastgltf::Asset const& asset, fastgltf::Primitive const& primitive,
                             GltfPrimitive& out)
        {
            out.second_uvs.reserve(out.vertices.size());
            for (Vertex const& vertex : out.vertices)
            {
                out.second_uvs.push_back(vertex.uv);
            }

            auto const                      uv  = primitive.findAttribute("TEXCOORD_1");
            fastgltf::Accessor const* const uvs =
                uv != primitive.attributes.cend()
                    ? checked_accessor(asset, uv->accessorIndex, fastgltf::AccessorType::Vec2, out.vertices.size(),
                                       "TEXCOORD_1")
                    : nullptr;
            if (uvs == nullptr)
            {
                log::warn("gltf: a material's occlusion uses TEXCOORD_1, which a primitive drawn with it "
                          "does not have; read with TEXCOORD_0");
                return;
            }
            fastgltf::iterateAccessorWithIndex<f32vec2>(
                asset, *uvs, [&](f32vec2 value, size_t index) { out.second_uvs[index] = value; });
        }
    }

    bool load_gltf(string const& path, GltfModel& model)
    {
        model = GltfModel{};

        auto data = fastgltf::GltfDataBuffer::FromPath(fs::path{path});
        if (data.error() != fastgltf::Error::None)
        {
            log::error("%s: %s", path.c_str(),
                       string{fastgltf::getErrorMessage(data.error())}.c_str());
            return false;
        }

        fastgltf::Parser parser{fastgltf::Extensions::KHR_materials_emissive_strength};
        vector<NodeExtras> extras;
        parser.setExtrasParseCallback(read_node_extras);
        parser.setUserPointer(&extras);
        auto loaded = parser.loadGltf(data.get(), fs::path{path}.parent_path(),
                                      fastgltf::Options::LoadExternalBuffers);
        if (loaded.error() != fastgltf::Error::None)
        {
            log::error("%s: %s", path.c_str(),
                       string{fastgltf::getErrorMessage(loaded.error())}.c_str());
            return false;
        }

        fastgltf::Asset& asset = loaded.get();
        if (asset.scenes.empty())
        {
            log::error("%s: no scenes", path.c_str());
            return false;
        }

        // Only located here; decode_gltf_image reads them later.
        model.images = std::make_shared<GltfImages const>(
            locate_images(asset, fs::path{path}.parent_path()));
        for (fastgltf::Material const& material : asset.materials)
        {
            model.materials.push_back(convert_material(material, asset));
        }

        // Primitives without a material get glTF's default one: white,
        // fully metallic and rough, as the spec defines it.
        optional<u32> default_material;

        // Each mesh is converted once, the first time a node uses it, so
        // meshes the default scene never instances are not loaded at all.
        vector<optional<u32>> mesh_ids(asset.meshes.size());
        auto load_mesh = [&](size_t source_index) -> optional<u32> {
            if (mesh_ids[source_index].has_value())
            {
                return mesh_ids[source_index];
            }

            fastgltf::Mesh const& source = asset.meshes[source_index];
            GltfMesh              mesh;
            mesh.name = string{source.name.c_str()};

            for (fastgltf::Primitive const& primitive : source.primitives)
            {
                GltfPrimitive converted;
                if (!convert_primitive(asset, primitive, converted))
                {
                    return nullopt;
                }
                if (converted.vertices.empty())
                {
                    continue;
                }

                if (primitive.materialIndex.has_value())
                {
                    if (*primitive.materialIndex >= asset.materials.size())
                    {
                        log::error("gltf: a primitive names material %zu, which the file does not have",
                                   *primitive.materialIndex);
                        return nullopt;
                    }
                    converted.material = static_cast<u32>(*primitive.materialIndex);
                }
                else
                {
                    if (!default_material.has_value())
                    {
                        default_material = static_cast<u32>(model.materials.size());
                        model.materials.emplace_back();
                    }
                    converted.material = *default_material;
                }
                if (model.materials[converted.material].second_uv_occlusion.any())
                {
                    read_second_uvs(asset, primitive, converted);
                }

                mesh.primitives.push_back(std::move(converted));
            }

            mesh_ids[source_index] = static_cast<u32>(model.meshes.size());
            model.meshes.push_back(std::move(mesh));
            return mesh_ids[source_index];
        };

        // Depth first, so a parent is always pushed before its children.
        // glTF forbids a node having two parents, so each is visited once.
        // Each node's glTF transform, relative to its parent and inheriting
        // its scale, until the nodes are converted below.
        vector<f32mat4> locals;

        // A node met twice has two parents or is its own ancestor, which glTF
        // forbids, and the second would never end.
        vector<u8> visited(asset.nodes.size(), 0);

        bool ok = true;
        auto visit = [&](size_t source_index, optional<u32> parent, auto& self) -> void {
            if (source_index >= asset.nodes.size() || visited[source_index] != 0)
            {
                log::error("%s: node %zu is not in the file, or is in its tree twice", path.c_str(), source_index);
                ok = false;
                return;
            }
            visited[source_index] = 1;
            fastgltf::Node const& source = asset.nodes[source_index];
            if (source.meshIndex.has_value() && *source.meshIndex >= asset.meshes.size())
            {
                log::error("%s: node %zu names mesh %zu, which the file does not have", path.c_str(), source_index,
                           *source.meshIndex);
                ok = false;
                return;
            }

            GltfNode node;
            node.name   = string{source.name.c_str()};
            node.parent = parent;
            if (source_index < extras.size())
            {
                node.moving = extras[source_index].moving;
                node.joint  = extras[source_index].joint;
                node.shape  = extras[source_index].shape;
                node.dome   = extras[source_index].dome;
                node.screen = extras[source_index].screen;
                node.asset  = extras[source_index].asset;
            }
            locals.push_back(to_glm(fastgltf::getTransformMatrix(source)));
            if (source.meshIndex.has_value())
            {
                node.mesh = load_mesh(*source.meshIndex);
                if (!node.mesh.has_value())
                {
                    ok = false;
                    return;
                }
            }

            u32 const index = static_cast<u32>(model.nodes.size());
            model.nodes.push_back(std::move(node));

            for (size_t const child : source.children)
            {
                self(child, index, self);
                if (!ok)
                {
                    return;
                }
            }
        };

        size_t const scene = asset.defaultScene.has_value() ? *asset.defaultScene : 0;
        if (scene >= asset.scenes.size())
        {
            log::error("%s: its default scene is %zu, which it does not have", path.c_str(), scene);
            return false;
        }
        for (size_t const root : asset.scenes[scene].nodeIndices)
        {
            visit(root, nullopt, visit);
            if (!ok)
            {
                return false;
            }
        }

        // Model-space transforms the glTF way, scale inherited: for the
        // bounds, and split into poses to convert each node to Transform's
        // convention, where scale is not inherited. A mirrored instance
        // needs its winding reversed, which a mesh shared with unmirrored
        // instances cannot have baked in, so that is logged; so is shear,
        // which a position, rotation and scale cannot hold.
        vector<f32mat4> world(model.nodes.size());
        vector<Pose>    poses(model.nodes.size());
        model.min = f32vec3{std::numeric_limits<f32>::max()};
        model.max = f32vec3{std::numeric_limits<f32>::lowest()};
        size_t instances = 0;
        size_t vertex_count = 0;

        for (size_t index = 0; index < model.nodes.size(); ++index)
        {
            GltfNode& node = model.nodes[index];
            world[index] = node.parent.has_value() ? world[*node.parent] * locals[index] : locals[index];
            poses[index] = decompose(world[index]);

            // Relative to the parent's position and rotation, not its scale.
            Pose const& pose = poses[index];
            if (node.parent.has_value())
            {
                Pose const&   above  = poses[*node.parent];
                f64quat const undo   = glm::conjugate(above.rotation);
                node.position = f32vec3{undo * (pose.position - above.position)};
                node.rotation = f32quat{undo * pose.rotation};
            }
            else
            {
                node.position = f32vec3{pose.position};
                node.rotation = f32quat{pose.rotation};
            }
            node.scale = f32vec3{pose.scale};

            // A physics shape is never drawn, so it is no part of the bounds.
            if (!node.mesh.has_value() || node.shape.kind != NodeShape::Kind::None)
            {
                continue;
            }

            if (pose.mirrored)
            {
                log::warn("gltf: node \"%s\" mirrors its mesh; drawn with the wrong winding",
                          node.name.c_str());
            }
            if (pose.sheared)
            {
                log::warn("gltf: node \"%s\" is sheared by an uneven scale above it; drawn "
                          "without the shear",
                          node.name.c_str());
            }

            for (GltfPrimitive const& primitive : model.meshes[*node.mesh].primitives)
            {
                ++instances;
                for (u32 corner = 0; corner < 8; ++corner)
                {
                    f32vec3 const local{(corner & 1u) != 0 ? primitive.max.x : primitive.min.x,
                                        (corner & 2u) != 0 ? primitive.max.y : primitive.min.y,
                                        (corner & 4u) != 0 ? primitive.max.z : primitive.min.z};
                    f32vec3 const at{world[index] * f32vec4{local, 1.0f}};
                    model.min = glm::min(model.min, at);
                    model.max = glm::max(model.max, at);
                }
            }
        }

        if (instances == 0)
        {
            log::error("%s: no triangle primitives in the default scene", path.c_str());
            return false;
        }

        size_t primitive_count = 0;
        for (GltfMesh const& mesh : model.meshes)
        {
            primitive_count += mesh.primitives.size();
            for (GltfPrimitive const& primitive : mesh.primitives)
            {
                vertex_count += primitive.vertices.size();
            }
        }

        log::info("gltf %s: %zu nodes, %zu meshes, %zu primitives drawn as %zu instances, "
                  "%zu vertices, %zu materials", path.c_str(), model.nodes.size(),
                  model.meshes.size(), primitive_count, instances, vertex_count,
                  model.materials.size());
        return true;
    }

    string gltf_image_path(GltfImages const& images, u32 index)
    {
        return index < images.sources.size() ? images.sources[index].path : string{};
    }

    bool decode_gltf_image(GltfImages const& images, u32 index, Pixels& pixels)
    {
        if (index >= images.sources.size())
        {
            log::error("gltf image %u: no such image", index);
            return false;
        }

        GltfImages::Source const& source = images.sources[index];
        if (!source.bytes.empty())
        {
            string const what = "gltf image " + std::to_string(index);
            return decode_pixels(source.bytes, what.c_str(), pixels);
        }
        if (!source.path.empty())
        {
            return load_pixels(source.path, pixels);
        }
        return false;   // located with an error already logged
    }

    bool decode_gltf_orm(GltfImages const& images, GltfOrm const& orm, Pixels& pixels)
    {
        // One decode when both parts are one image, as exporters often do.
        optional<Pixels> occlusion;
        optional<Pixels> metal_rough;
        if (orm.metal_rough.has_value())
        {
            metal_rough.emplace();
            if (!decode_gltf_image(images, *orm.metal_rough, *metal_rough))
            {
                metal_rough.reset();
            }
        }
        if (orm.occlusion.has_value())
        {
            if (orm.occlusion == orm.metal_rough)
            {
                occlusion = metal_rough;
            }
            else
            {
                occlusion.emplace();
                if (!decode_gltf_image(images, *orm.occlusion, *occlusion))
                {
                    occlusion.reset();
                }
            }
        }

        optional<Pixels> packed = pack_orm(occlusion ? &*occlusion : nullptr,
                                           orm.occlusion_strength,
                                           metal_rough ? &*metal_rough : nullptr);
        if (!packed.has_value())
        {
            return false;
        }
        pixels = std::move(*packed);
        return true;
    }
}
