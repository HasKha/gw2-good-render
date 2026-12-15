// A ring painted on the ground around a point, like the game's telegraphs. GroundCircle.h draws it.
// - It follows the ground's slopes and steps. A world_quad cannot. It is flat, so on uneven ground part of it sinks
//   in and part floats.
// - It never paints a character standing in it.
//
// One triangle covers the target. Each pixel finds the point of the world it shows. That point lies along the pixel's
// ray from the camera, at the scene's view depth. It is on the ring when its distance from the centre, across the
// ground, is within half the thickness of the radius.
#include "../../include/good_render.hlsli"

cbuffer Constants : register(b0)
{
    float3 camera_right; float tan_half_width;
    float3 camera_up;    float tan_half_height;
    float3 camera_front; float z_far;
    // The camera's position minus the circle's centre, in metres. Small numbers keep their precision far from the
    // map's origin.
    float3 camera_from_centre; float radius;
    float4 colour;
    float2 target_size; float thickness; float padding;
};

Texture2D<float> linear_depth : register(t0);
Texture2D<float4> mask : register(t1);

struct VSOut { float4 position : SV_Position; };

VSOut vsWholeTarget(uint id : SV_VertexID)
{
    // One triangle over all of clip space: (-1,-1), (3,-1), (-1,3).
    VSOut output;
    output.position = float4(id == 1 ? 3.0f : -1.0f, id == 2 ? 3.0f : -1.0f, 0.0f, 1.0f);
    return output;
}

float4 psMain(VSOut input) : SV_Target
{
    float2 pixel = input.position.xy;
    float depth = goodRenderSceneDepth(linear_depth, pixel, target_size, z_far);
    // The pixel's ray, scaled to 1 along the camera's front. So ray * depth is the point at that view depth.
    float2 ndc = float2(pixel.x / target_size.x * 2.0f - 1.0f, 1.0f - pixel.y / target_size.y * 2.0f);
    float3 ray = camera_front + camera_right * (ndc.x * tan_half_width) + camera_up * (ndc.y * tan_half_height);
    float3 from_centre = camera_from_centre + ray * depth;

    // Distance across the ground (y is up), so the ring keeps its radius on a slope. Its edge fades over one pixel's
    // width at that depth. fwidth() would not do. Across a depth edge, such as a character's outline,
    // neighbouring pixels show points metres apart. The ring would fade along every outline it crossed.
    float across = length(from_centre.xz);
    float outside = abs(across - radius) - thickness * 0.5f;
    float pixel_width = depth * 2.0f * tan_half_height / target_size.y;
    float alpha = saturate(0.5f - outside / pixel_width);

    // Never paint the sky or a character.
    if (depth >= z_far || goodRenderIsCharacter(mask, pixel, target_size))
    {
        alpha = 0.0f;
    }
    return float4(colour.rgb, colour.a * alpha);
}
