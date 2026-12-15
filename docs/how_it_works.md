# How it works

## Why not a Nexus event

Nexus's `Events.Raise` calls every subscriber while holding one recursive mutex (`Host/Events/EvtApi.cpp` in Nexus).
Every event of every addon shares that mutex. Drawing inside it would block every other thread that raises an event
until the drawing ends. That includes arcdps's combat events on the game's thread.

So the subscribers are a table in shared memory. The service calls each one directly, with no lock.

## The block

- **The block** is a named file mapping, `GW2GoodRender.v1.<pid>`. The service and each subscriber open it, in any
  order. The first to open it creates it, zeroed. All zeroes means no subscribers and no service, so nobody has to set
  it up. `v1` names the layout, which never changes. A new layout would get a new name.
  - It is not Nexus's DataLink. `DataLink.Share` allocates in Nexus's memory, not a file mapping
    (`Core/DataLink/DlApi.cpp`, called with `aIsPublic` false). Only addons loaded by Nexus reach it. Community
    Challenge Mode can also be loaded by arcdps, or as a `d3d11.dll` proxy, and uses the same block.
  - DataLink's memory is also not zeroed (`new char[size]`). The block must start zeroed. `Share` returns the same
    pointer to every caller, so no caller can tell whether it came first and should clear it.
- **A subscriber claims a slot** with an atomic compare-and-swap, in `subscribe()`.
- **The service publishes the versions it calls** in `oldest_served` and `newest_served`. It skips the slots of any
  other version.
- **The service counts each call into a slot before it reads the slot's callback.** So `unsubscribe()` can clear the
  callback, then wait for the count to drop to zero. You can unload as soon as `unsubscribe()` returns.
- **Every pointer in the Moment is valid only during your callback.** `camera`, `map`, `mumble_link`, `draw_list`,
  `world_quad`, `world_billboard`, `push_depth` and `pop_depth` point into the service.
- **The service draws what you collected before it counts your call out.** So the textures you pass may be your own.
  World quads go through the same shaders as the draw list. They test each pixel's view depth against `linear_depth`.
- **Once a frame, outside any moment, the service frees the slot of any subscriber that unloaded without
  unsubscribing.** So it never calls into freed memory.

## One follower of the frame at a time

To follow the frame, the service detours the game's D3D11 calls to find where each moment falls. If two addons did it
at once, each would read the other's drawing as the game's frame moving.

Community Challenge Mode follows the frame while the service is not loaded. It hands over when the service loads. The
two agree on who follows through a separate mapping, outside `good_render.h`. You take no part in it.
