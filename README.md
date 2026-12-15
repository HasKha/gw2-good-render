# GW2 Good Render

<img width="2546" height="1108" alt="image" src="https://github.com/user-attachments/assets/509b2d32-6319-48e5-9576-ef21c8307428" />

A [Nexus](https://raidcore.gg/Nexus) addon for Guild Wars 2 that lets other addons draw *inside* the game's frame.

Nexus calls its render callback after the game has drawn everything. Anything drawn there covers the game's windows.
GW2 Good Render follows the game's frame instead. It calls its subscribers at six moments along the way.
An addon that draws at `MOMENT_BEFORE_WINDOWS` shows over the HUD and under every window.
An addon can also draw into the world before post-processing, using the scene's depth.

On its own it draws nothing. While it is loaded, addons that support it draw at its moments. When it is not, they draw
as before. You can load or unload it at any time. Addons switch at the next frame.

## Installing

Download `GoodRender.dll` from [Releases](https://github.com/HasKha/gw2-good-render/releases) into your Nexus
`addons` folder. Then load it from Nexus's addon list.

## For addon developers

The whole contract is one header, [`include/good_render.h`](include/good_render.h). Add this repository as a
dependency. Then add `gw2-good-render/include` to your include path.

Check the header for details.

### Subscribing

You must subscribe at load and unsubscribe at unload. If you don't unsubscribe, the service may call bad memory and
cause a crash.

The service (GoodRender.dll) does not need to be loaded first. Addons can be loaded in any order.
Once the service loads, it calls every subscriber, whether they subscribed before it or after.

```cpp
#include "good_render.h"

good_render::Link GoodRender;
good_render::Slot* GoodRenderSlot = nullptr;

void AddonLoad(AddonAPI* api) {
    GoodRender = good_render::open();
    if (GoodRender.block != nullptr) {
        GoodRenderSlot = good_render::subscribe(*GoodRender.block, OnMoment, 0);
    }
}

void AddonUnload() {
    if (GoodRenderSlot != nullptr) {
        good_render::unsubscribe(*GoodRenderSlot);
        GoodRenderSlot = nullptr;
    }
    good_render::close(GoodRender);
}
```

- **The order** decides who draws over whom. Use `0` unless you have a reason not to. Community Challenge Mode uses
  `1000` so its mechanics show over everything else.
- **Read `unsubscribe()`'s comment** before you call it.

### In the callback

The service calls your callback at every moment of every frame. Return early from the moments you don't use.

```cpp
void OnMoment(const good_render::Moment* moment) {
    if (moment->moment != good_render::MOMENT_BEFORE_WINDOWS) {
        return;
    }
    // draw
}
```

Your callback runs on the game's render thread, in the middle of the game's frame. Read the comment on
`Moment::context` before you touch it.

### Drawing ImGui

Draw into `moment->draw_list` as you would into Nexus's background list. A few things differ. See `Moment::draw_list`.

```cpp
bool DrawnInMoment = false;

void OnMoment(const good_render::Moment* moment) {
    if (moment->moment != good_render::MOMENT_BEFORE_WINDOWS) {
        return;
    }
    DrawMyThings(moment->draw_list);
    DrawnInMoment = true;
}
```

### Drawing in the world

A draw list is flat. It draws over everything. A shape behind a wall shows through it.

At the world's moments, `moment->world_quad` and `moment->world_billboard` draw textured quads at points in the world.
Units: MumbleLink's metres. Their last argument, a `HiddenBehind`, picks what hides them: the whole scene, only
characters, or nothing. You do not handle depth.

```cpp
void OnMoment(const good_render::Moment* moment) {
    if (moment->moment != good_render::MOMENT_WORLD_FINISHED || !moment->world_quad) {
        return;
    }
    // A strip on the ground from a to b.
    const float corners[4][3] = {{a.x - side.x, a.y, a.z - side.z}, {b.x - side.x, b.y, b.z - side.z},
                                 {b.x + side.x, b.y, b.z + side.z}, {a.x + side.x, a.y, a.z + side.z}};
    const float uvs[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    moment->world_quad(corners, uvs, stripTexture, IM_COL32_WHITE, good_render::HIDDEN_BEHIND_SCENE);

    // An icon facing the camera, one metre across, seen through walls.
    moment->world_billboard(iconPosition, 0.5f, 0.5f, iconTexture, IM_COL32_WHITE, good_render::HIDDEN_BEHIND_CHARACTERS);

    // A label beside it, flat over the world.
    moment->draw_list->AddText(labelPosition, IM_COL32_WHITE, "Label");
    DrawnInMoment = true;
}
```

When `world_quad` and `world_billboard` are null, draw on `draw_list`, or fall back to Nexus.

To hide what you draw on `draw_list` behind the world, push the world point it stands for. It works at every moment.

```cpp
moment->push_depth(markerPosition, good_render::HIDDEN_BEHIND_SCENE);
moment->draw_list->AddImage(markerIcon, iconMin, iconMax);
moment->draw_list->AddText(labelPosition, IM_COL32_WHITE, "Marker");
moment->pop_depth();
```

For anything else, [use your own shaders](docs/your_own_shaders.md).

### Falling back to Nexus

Keep drawing in Nexus's render callback, but only on frames the service did not draw:

```cpp
void AddonRender() {
    if (DrawnInMoment) {
        DrawnInMoment = false;
        return;
    }
    DrawMyThings(ImGui::GetBackgroundDrawList());
}
```

A frame's moments all come before its Present. So a frame the service did not reach still draws through Nexus, with
no gap. This covers loading screens, the full map, and the service not being loaded.

### The camera

`moment->camera` is the camera the game drew the frame with.

Use it instead of the live MumbleLink. The live one may already be a frame ahead, so shapes on the ground slip while
you zoom. For the rest of MumbleLink, read `moment->mumble_link`, a copy from the same frame.

To place an ImGui point over the world:

```cpp
bool ToScreen(const good_render::Camera& camera, const glm::vec3& world, ImVec2& screen) {
    const glm::vec4 clip = glm::make_mat4(camera.view_projection) * glm::vec4(world, 1.f);
    if (clip.w <= 0.f) {
        return false;
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    screen = ImVec2((clip.x / clip.w * 0.5f + 0.5f) * display.x, (0.5f - clip.y / clip.w * 0.5f) * display.y);
    return true;
}
```

When the game renders below the monitor's resolution, it stretches the scene over the window. So `ToScreen` scales by
the window's size. To test a point against the game's depth, see `Camera`.

### The moments

The service calls them in this order:

- `MOMENT_AFTER_OPAQUE`: geometry the game's ground telegraphs should paint over.
- `MOMENT_AFTER_DECALS`: shapes on the ground, under water, particles and effects.
- `MOMENT_SURFACE_END`: anything in the world that should go through post-processing.
- `MOMENT_WORLD_FINISHED`: icons and shapes in the world, through `world_quad`. The world is finished. The game has
  drawn no UI yet.
- `MOMENT_BEFORE_WINDOWS`: an overlay. Over names and the HUD, under every window and the tooltip.
- `MOMENT_UI_FINISHED`: over the game's whole UI, under Nexus's and every addon's windows.

Up to `MOMENT_WORLD_FINISHED`, the bound target is the scene. It can be smaller than the window. See `Moment::width`.

### How it works

The service and its subscribers share a block of memory, not a Nexus event. See
[docs/how_it_works.md](docs/how_it_works.md).

## Versions

Releases are tagged `vMajor.Minor.Build`, the form Nexus's updater reads.

Every addon shares one block, whatever header it was built against. The service calls each subscriber with the
`Moment` of that subscriber's `MOMENT_VERSION`. It serves its own version, and older ones down to the oldest it still
supports.

- **Build against the latest header.** Any older `MOMENT_VERSION` is deprecated and may stop being served at any time.
- **The service skips subscribers it does not serve**: newer than the service, or older than the oldest it supports.
  Those draw through Nexus, as without the service.
- **`good_render::served(*block)` says whether the service calls you right now.** Use it to tell your users.
