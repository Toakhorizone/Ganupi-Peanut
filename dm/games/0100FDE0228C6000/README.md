# Taxi Chaos 2 (`0100FDE0228C6000`)

<!-- PEANUTS: a Ganupi profile and note (neither Banana Native nor Peanuts Native has one for this title). -->

Update 1.0.5 (v327680) over the base game (v0), SDK 20.5.13. Unreal Engine 5.6.0 (`SDK MW+EpicGames+UnrealEngine-5_6_0` in `main`; `SF_GLSL_SWITCH` shaders), NVN. Modules `main`, `subsdk0` (NintendoSDK_movie, which `main` imports from) and `sdk`.

## Status

**Not run yet.** The profile is the survey's guess. A pack made from it on a PC (2026-12-23) is complete: all three modules rewritten, all 13,252 shaders translated, every one of the 17,561 shader modules valid for Vulkan 1.3.

## Tested on

Nothing yet.

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.0.5 (`v327680`) | update | `61f6d5009319cc558b7359d79eee524a` | the tables are this version's |

The base game's `main` (`171eab75…`) is not registered: only the update is.

## Files and shaders

- 20 RomFS files in the update: an IoStore container, `Mango/Content/Paks/Mango-Switch.utoc` / `.ucas` (the profile's `romfs_marker`), beside `Mango-Switch.pak` and a `global.utoc` / `.ucas`, as [Minecraft Dungeons II](../0100A7C01B792000/README.md) (Unreal 5.6.1).
- The shaders are in the container's IoStore shader libraries, `ShaderArchive-Global-…` and `ShaderArchive-Mango-…`, each for `SF_GLSL_SWITCH` and `SF_GLSL_SWITCH_MOBILE`, Oodle-compressed (2,422 Mermaid streams).
- **How the tables were made:** on a PC, `shader_split.py` with `DM_UE_DECODE` and `DM_OODLE_OOZ` (the open-source ooz decoder, `unoodle`, [dm/third_party/ooz](../../third_party/ooz/README.md)) on the update's RomFS and `main`: 13,252 shaders (compute 3,367, geometry 6, pixel 7,185, vertex 2,694; game 8,636, global 4,616) in 5 s, no stream failed.

## Memory

The survey's guess for Unreal, as Minecraft Dungeons II uses it: `mem_reserve 0x1028000000`, `mem_alias 0x1000000000`, `app_pool 0xCD500000`; the NPDM declares 20 MB of system resource and a 39-bit address space.

The rewriter knows this `main`'s engine parts: the allocator (`FMallocBinned3`, Unreal 5.6's slot layout) and the engine region, `t.MaxFPS`, `rhi.SyncInterval` and `r.Streaming.PoolSize`.

## Open

- Everything on a device: start, picture, frame rate, both drivers.
- A choice of frame rates: none is offered until a run was measured; the engine's own limit is found, so `fps_target` can be used.
- The base game without the update.
