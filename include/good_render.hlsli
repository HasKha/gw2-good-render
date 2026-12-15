#ifndef GOOD_RENDER_HLSLI
#define GOOD_RENDER_HLSLI

// GW2 Good Render's depth test, for your own shader drawing at a moment. world_quad's shader makes the same test, so
// your drawing hides the same way. Include this file in your HLSL. See docs/your_own_shaders.md.
//
// - Bind the Moment's `linear_depth`. For GOOD_RENDER_HIDDEN_BEHIND_CHARACTERS, bind its `mask` too.
// - Pass these functions the Moment's width, height and z_far.
// - `pixel` is the pixel's SV_Position.xy in the bound target.
// - Depths are view depths in metres, along the camera's front from its position. That is clip w with the Camera's
//   projection.

// good_render.h's HiddenBehind.
#define GOOD_RENDER_HIDDEN_BEHIND_NOTHING 0
#define GOOD_RENDER_HIDDEN_BEHIND_CHARACTERS 1
#define GOOD_RENDER_HIDDEN_BEHIND_SCENE 2

// The mask's alpha * 255 on characters. See the Moment's `mask`.
#define GOOD_RENDER_CHARACTER_TAG 5u

// How far behind the scene a pixel fades out, in metres. It softens the edge where a wall cuts across your drawing.
// world_quad uses the same 8 inches.
#define GOOD_RENDER_FADE 0.2032f

// The texel under `pixel` in a scene texture of `size` texels.
// - Up to WORLD_FINISHED, the scene is the bound target, and the pixel is the texel.
// - In the game's UI, the scene is smaller than the bound target whenever the game renders below the window's size.
//   This maps the pixel by its fraction of the target.
int3 goodRenderSceneTexel(uint2 size, float2 pixel, float2 target_size)
{
    return int3(pixel * float2(size) / target_size, 0);
}

// The view depth of what the game drew opaque under `pixel`, in metres. The sky is z_far.
float goodRenderSceneDepth(Texture2D<float> linear_depth, float2 pixel, float2 target_size, float z_far)
{
    uint2 size;
    linear_depth.GetDimensions(size.x, size.y);
    return linear_depth.Load(goodRenderSceneTexel(size, pixel, target_size)) * z_far;
}

// Whether the game drew a character under `pixel`: a player, an NPC, a pet.
bool goodRenderIsCharacter(Texture2D<float4> mask, float2 pixel, float2 target_size)
{
    uint2 size;
    mask.GetDimensions(size.x, size.y);
    float tag = mask.Load(goodRenderSceneTexel(size, pixel, target_size)).a * 255.0f;
    return (uint)round(tag) == GOOD_RENDER_CHARACTER_TAG;
}

// How much of a pixel at `view_depth` shows, 0 to 1, given what `hidden_behind` names. It is 1 in front of the scene,
// and fades to 0 over GOOD_RENDER_FADE behind it. Multiply your colour's alpha by it. It reads `mask` only for
// GOOD_RENDER_HIDDEN_BEHIND_CHARACTERS.
float goodRenderVisible(Texture2D<float> linear_depth,
                        Texture2D<float4> mask,
                        float2 pixel,
                        float2 target_size,
                        float z_far,
                        float view_depth,
                        uint hidden_behind)
{
    if (hidden_behind == GOOD_RENDER_HIDDEN_BEHIND_NOTHING ||
        (hidden_behind == GOOD_RENDER_HIDDEN_BEHIND_CHARACTERS && !goodRenderIsCharacter(mask, pixel, target_size)))
    {
        return 1.0f;
    }
    float scene = goodRenderSceneDepth(linear_depth, pixel, target_size, z_far);
    return saturate((scene - view_depth) / GOOD_RENDER_FADE + 1.0f);
}

#endif
