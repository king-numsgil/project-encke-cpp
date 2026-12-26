// Depth-only pass into one shadow map: a sun cascade or a spot light. No
// fragment stage; the rasteriser writes depth by itself. But for materials with
// holes in them, which have a pipeline of their own, at the end.
//
// The instance index is (shadow view * max objects + object), pre-flattened
// on the CPU into each indirect draw's firstInstance, and addresses the
// object -> map clip matrix directly. That matrix was composed in f64 from
// the light's view and the object's model, so the large world translations
// cancelled before anything was narrowed.
//
// SV_VulkanInstanceID, not SV_InstanceID: Slang lowers SV_InstanceID to
// InstanceIndex - BaseInstance to match D3D, which would drop firstInstance.

//
// Geomorphing objects morph here exactly as in the G-buffer pass, by their
// distance from the camera, not the light, so they cast the surface they
// draw.

import lib.bindless;
import lib.cutout;
import lib.gpu_types;
import lib.morph;

struct VertexIn
{
    float3 position : POSITION;
};

[shader("vertex")]
float4 vertex_main(VertexIn input, uint instance : SV_VulkanInstanceID, uint vertex : SV_VulkanVertexID) : SV_Position
{
    GpuObject object   = load_object(instance % load_frame().counts.z);
    float3    position = input.position;
    if (is_terrain(object))
    {
        position = morph_vertex(object, load_terrain_vertex(object, vertex), position, float3(0.0f, 1.0f, 0.0f))
                       .position;
    }
    return mul(load_shadow_matrix(instance), float4(position, 1.0f));
}

struct CutoutIn
{
    float3 position : POSITION;
    float2 uv       : TEXCOORD;   // a glTF's, which nothing stretches
};

struct CutoutOut
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
    nointerpolation uint object : OBJECT;
};

[shader("vertex")]
CutoutOut cutout_vertex(CutoutIn input, uint instance : SV_VulkanInstanceID)
{
    CutoutOut output;
    output.position = mul(load_shadow_matrix(instance), float4(input.position, 1.0f));
    output.uv       = input.uv;
    output.object   = instance % load_frame().counts.z;
    return output;
}

// Both sides, as the G-buffer draws them. The noise stays the same from frame to
// frame: the lighting's filter averages it, and nothing else would.
[shader("fragment")]
void cutout_fragment(CutoutOut input, bool front : SV_IsFrontFace)
{
    GpuObject object = load_object(input.object);
    if (!cutout_solid(object, input.uv, input.position.xy, 0.0f) || (!front && !is_double_sided(object)))
    {
        discard;
    }
}
