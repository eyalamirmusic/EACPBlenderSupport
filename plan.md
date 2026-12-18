# Flagship demo plan: "The Vault", a night-time collector's gallery

## What the demo shows
- A 60-90 s cinematic loop through a small museum vault at night, plus a free-orbit mode, `--check`, and a web page like the other demos.
- A polished marble floor and a glass vitrine show ray-traced reflections and refraction.
- Each exhibit shows off one material:
  - a car-paint sculpture: metallic flakes under clearcoat
  - a velvet cushion: sheen
  - a brushed-steel watch: anisotropy
  - a beetle and soap film: iridescence
  - a cut diamond: dispersion
  - a jade lamp: diffuse transmission
- Every surface uses authored, high-resolution texture sets: albedo, normal, ORM and height, all block-compressed.
- Lighting: a rectangular area light, spotlights with soft ray-traced shadows, ray-traced ambient occlusion, an emissive neon sign, and a real `.hdr` environment.
- Post-processing: temporal antialiasing, depth of field, auto-exposure, colour grading and volumetric light shafts.

## Ray-tracing design: we own the interface and the split
- One "trace" interface lives in the blocks library. It takes rays and writes hits (distance, normal, triangle, instance, barycentrics) into textures.
- Two back ends sit behind it:
  - a compute BVH ray tracer, built entirely in this repo;
  - hardware ray queries, using the new eacp feature below.
- This repo picks the back end. Compute runs on the web and on devices without ray tracing, at a lower quality tier. Hardware runs where the device reports support.
- Everything after the trace step is shared and lives here: shading at hit points, denoising, TAA, blending with environment lighting.

## Work in this repo, in order
1. Texture pipeline: KTX2/BC loading, anisotropic sampling, texture arrays to get past the 16-slot ceiling.
2. Thin G-buffer prepass (depth, normals, roughness, motion vectors), then TAA, auto-exposure and colour grading.
3. The new materials: sheen, anisotropy, iridescence, dispersion, diffuse transmission, multiscatter GGX, a flake layer.
4. Rectangular area lights (LTC) and soft shadows.
5. The trace interface and the compute back end: BVH build and refit, traversal kernels within WebGPU's default limits, a denoiser, compositing.
6. Ray-traced reflections, shadows and AO on top of it; volumetric light shafts and depth of field.
7. Asset: a procedural `Vault.py` Blender generator with baked or procedural texture sets.
8. The demo app, a headless check, and golden images per material.
9. After step 5 works: the eacp ray-query change, then the hardware back end behind the same interface, tested to match compute.

## Work in eacp, as its own change through a workspace
- A device flag for ray-query support; false on WebGPU and on unsupported devices.
- Acceleration structures:
  - bottom level from existing vertex and index buffers;
  - top level from instances (transform, ID, mask);
  - build, rebuild and refit recorded in a frame, with eacp handling scratch memory and barriers.
- Binding them on compute and render passes. On Metal this includes marking every referenced bottom-level structure as resident.
- An inline ray query in the shader language: a closest-hit result, a candidate loop for alpha testing, and an "any hit" flag for shadow rays.
- Emitters:
  - Metal intersection query;
  - HLSL RayQuery built with DXC at Shader Model 6.5;
  - GLSL ray-query extension compiled to SPIR-V 1.4;
  - a clear error on the web.
- Precompiled-shader targets for DXIL and the newer SPIR-V, and the Vulkan device enabling the ray-tracing extensions when present.
- GPU tests reading hits back on all three backends, a small ray-traced-shadows sample, and a README section.
- Deliberately not in eacp: the compute ray tracer, the fallback choice, denoising, shading.
- Optional, separate eacp change: bindless textures, which would replace the texture-array workaround at hit points.

## Decisions
- Textures: all generated in Blender. `Vault.py` builds procedural materials and bakes them to texture sets, so everything is reproducible from source and no scanned assets are committed.
- eacp ray queries: start once the compute back end works, so the trace interface is proven before eacp's API is shaped around it.
- Web: a reduced tier, chosen automatically. Same scene and materials, but quarter-resolution rays, one bounce and lighter effects.
- Delivery: one long-lived branch holding all the work, merged once the demo is done. The eacp change stays its own branch in a workspace.
