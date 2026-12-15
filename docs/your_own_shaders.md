# Drawing with your own shaders

`world_quad` and `draw_list` draw textured quads. For anything else, draw on `moment->context` with your own shaders.
For example:

- a shape that lies on the ground's slopes
- a mesh
- an effect
- a depth written into `linear_depth_target`

Read the comments on `context` and `linear_depth_target` in [`good_render.h`](../include/good_render.h) before you
draw. They list what you must restore and what you must never write.

- [`examples/ground_circle`](../examples/ground_circle) is a complete example. It paints a ring on the terrain, as the
  game paints its telegraphs. It never paints a character standing in it.
- [`include/good_render.hlsli`](../include/good_render.hlsli) holds the test `world_quad` uses to hide its quads, and
  the pieces of that test. Include it in your shaders.

## Compiling

Compile your shaders at build time with the Windows SDK's `fxc`, into headers your addon includes. `GroundCircle.h`
in the example has its two `fxc` commands.

**Never compile at load** with `D3DCompile`. It uses the player's `d3dcompiler_47.dll`. Under Wine and Proton, that is
Wine's HLSL compiler, which accepts less than Microsoft's. A shader that compiles on Windows can fail there, and then
nothing shows on screen.

Convert GLSL shaders at build time too:

1. glslang, to SPIR-V.
2. SPIRV-Cross, to HLSL.
3. `fxc`.

DXC does not work here. It outputs DXIL, which Direct3D 11 cannot load.
