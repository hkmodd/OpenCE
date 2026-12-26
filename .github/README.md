# hkmodd's OpenCE workshop

[OpenCE](https://github.com/OpenCommunityEdition/OpenCE) is Halo: Combat Evolved, decompiled and running natively
on Windows, Linux, Android and the web. **To play it, get it there.** This fork is where I build three things for it:
real HDR, performance, and native VR. What is ready goes to OpenCE as a pull request.

| | Branch | State |
| --- | --- | --- |
| **HDR** | [`fix/hdr-perfect`](https://github.com/hkmodd/OpenCE/tree/fix/hdr-perfect) | In review: [#980](https://github.com/OpenCommunityEdition/OpenCE/pull/980), and [#983](https://github.com/OpenCommunityEdition/OpenCE/pull/983) for NVIDIA's driver |
| **Performance** | [`perf/gl-driver-waits`](https://github.com/hkmodd/OpenCE/tree/perf/gl-driver-waits) | Works, last checks before its pull requests |
| **Native VR** | [`feature/vr-openxr`](https://github.com/hkmodd/OpenCE/tree/feature/vr-openxr) | Playable, being finished |

## HDR

The game's lights go past white on an HDR display instead of stopping at it. Off by default. The branch fixes what
had HDR hidden from the menus: reflections that burnt white over tyre tracks (found and fixed by
[Erik117-debug](https://github.com/Erik117-debug)), dark middle tones, and it gives HDR its own page with a
calibration screen, in Custom Edition maps too.

![Sidewinder with HDR: tyre tracks burnt white on the left, right on the right](fork/tyre-tracks.jpg)

*The same drive one frame apart: without the fix, and with it.*

## Performance

The Modern shadows and lighting for less time, with the same settings, resolution and distances: objects posed once
for all their shadow maps, casters drawn together, maps kept between frames, no waiting for the driver in the middle
of a frame. A Windows compiler profile trained on heavy battles goes with it.

| The Silent Cartographer's landing, 32 times the enemies | OpenCE `testing` | With this work |
| --- | --- | --- |
| Frames a second in the heaviest part | 53-59 | 99 |

Two runs of each on 27 December 2026 on one machine, with the options of a release: Ryzen 7 7800X3D, RTX 4080, Windows,
2560x1440, 4x MSAA, no frame cap. Another program was using one processor core during all of them.
AMD and Intel graphics, Linux, Android and the web are not measured.

## Native VR

Halo CE in a headset through OpenXR, inside the engine: `display.vr`, off by default. Both hands are yours. Hold the
weapon by its grip, steady it with the other hand, reload from the hip, throw grenades with the arm, drive the
Warthog by its wheel, and play online with people who have no headset. How it is built:
[docs/vr.md](https://github.com/hkmodd/OpenCE/blob/feature/vr-openxr/docs/vr.md).

It learnt from [astromaddie/HaloCE-VR](https://github.com/astromaddie/HaloCE-VR) and
[HaloCE-DecompRemix-VR](https://github.com/moistman42069/HaloCE-DecompRemix-VR-PC-Android).

## Already in OpenCE

| Pull request | What it does |
| --- | --- |
| [#280](https://github.com/OpenCommunityEdition/OpenCE/pull/280) | HDR rendering with tone mapping |
| [#286](https://github.com/OpenCommunityEdition/OpenCE/pull/286) | High-res text fitted to a Custom Edition language's letters |
| [#294](https://github.com/OpenCommunityEdition/OpenCE/pull/294) | A scenario's titles stay under the menus |
| [#302](https://github.com/OpenCommunityEdition/OpenCE/pull/302) | Bodies no longer float or sink in walls on clients |
| [#303](https://github.com/OpenCommunityEdition/OpenCE/pull/303) | Shader keys compared a word at a time |
| [#304](https://github.com/OpenCommunityEdition/OpenCE/pull/304) | Room for 2048 transparent geometry groups a frame, from 384 |
| [#305](https://github.com/OpenCommunityEdition/OpenCE/pull/305) | Debug model vertices kept off the stack |
| [#327](https://github.com/OpenCommunityEdition/OpenCE/pull/327) | The PC menus in the language of your Custom Edition |
| [#375](https://github.com/OpenCommunityEdition/OpenCE/pull/375) | Bodies fallen out of the map left to the host |
| [#376](https://github.com/OpenCommunityEdition/OpenCE/pull/376) | Idle textures dropped by time, not by frames |
| [#433](https://github.com/OpenCommunityEdition/OpenCE/pull/433) | No waiting on the driver before each frame is shown |
| [#470](https://github.com/OpenCommunityEdition/OpenCE/pull/470) | Faster texture lookups for menus and HUD |
| [#471](https://github.com/OpenCommunityEdition/OpenCE/pull/471) | Collision loops skip what they miss sooner |
| [#472](https://github.com/OpenCommunityEdition/OpenCE/pull/472) | A faster `fmod` with the same results |

## The other branches

`deploy` is the build I played on until November 2026, with most of my experiments of that time together. The branches under
`archive/` are those experiments one by one, and the branches of pull requests already merged. They are kept for
reference and are not up to date with OpenCE.

The code is under OpenCE's licence, [AGPL-3.0-or-later](../LICENSE). You need your own copy of the game's data.
