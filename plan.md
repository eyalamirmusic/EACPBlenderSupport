# EACPBlenderSupport: work plan

Goal: load models made in Blender into eacp apps, render them well (PBR, skinning,
animation, lights, environment lighting) on every eacp GPU backend (Metal, D3D12,
Vulkan, WebGPU), and ship a set of demo apps on top.

Paths starting `eacp/` are in an eacp checkout at `develop`.

---

## 1. What eacp gives us for 3D

eacp has **no 3D scene or model layer** (no mesh/material/scene types, no glTF/OBJ
code). Its **GPU layer is a complete 3D-capable RHI**, so the renderer is written
here on top of it.

| Need | eacp support | Where |
| --- | --- | --- |
| Backends | Metal, D3D12, Vulkan (Linux/Android), WebGPU (web) behind one API | `eacp/Lib/eacp/GPU/README.md` §"The pieces", §"The web" |
| Shaders | C++ EDSL (`ShaderProgram`, `define()`, `Uniform<…>`, `EACP_SHADER`) emitting MSL/HLSL/GLSL/WGSL; hand-written `ShaderSource` also possible | `GPU/Codegen/ShaderProgram.h`, README §"A shader" |
| Build-time shader compile | `EACP_SHADER_SET()` + `eacp_add_precompiled_shaders` | `GPU/Codegen/ShaderSets.h`, `eacp/CMake/PrecompiledShaders.cmake` |
| Shader variants | `overrideConstant<T>` / `OverrideValues` (function constants / spec constants) | README §"Overrides" |
| Vertex/index buffers | `ShaderProgram::setVertices/setIndices` (u16/u32), or app-owned `Buffer`s via `RenderPass::bind(program, vertices)` + `drawIndexed` (what PhysicsGame does) | `GPU/Frame/RenderPass.h` (`bind`, `drawIndexed*`) |
| Vertex formats | Float1–4, packed `UNorm8x4`, `Float16x2/4`, `SNorm16x2/4` and integer inputs in the EDSL; every 8/16/32-bit int/norm in a hand-written `VertexLayout` | `GPU/Codegen/PackedVertex.h`, `GPU/Pipeline/VertexLayout.h` |
| Instancing | `instanceInput`, `setInstances`, `drawIndexedInstanced` | `ShaderProgram.h` header comment; `Apps/GPU/Instancing` |
| Indirect draws, occlusion queries | `drawIndirect`, `drawIndexedIndirect`, `OcclusionQueries` (none on web) | README §"Indirect draws", §"Occlusion queries" |
| Depth | `GPUView::setDepth`, `RenderPipelineDescriptor{depth, depthCompare, depthWrite, depthBias}`, reversed Z (`Mat4::perspectiveReversedZ`), D32F (fixed format) | README §"Pipeline state", §"Depth"; `GPU/View/GPUView.h` |
| Culling/winding | `CullMode`, `frontFace`; CCW front = **glTF's convention** | README §"Face culling" |
| Blending | presets + full `BlendState` | README §"Blending past the four named modes" |
| MSAA | `GPUView::setSampleCount`, multisampled render targets with resolve | README §"Multisampling a target" |
| Render to texture | `TextureDescriptor::renderTarget`, passes into level/slice/cube face, up to 8 targets (`setFragment(target, value)` in the EDSL) | README §"Rendering into a texture", §"Several targets at once" |
| Textures | 2D, cube, 2D array, cube array, 3D; uploaded or GPU-written; `makeTextureFromSubresources`; 16 slots per program | README §"Arrays, cube arrays and volumes" |
| Formats | RGBA8 (+sRGB), RGBA16F/32F, RG11B10F, RGB9E5, BC1–7 (+sRGB), 16-bit unorm, ints | README §"Texture formats" |
| Mipmaps | CPU chain (`mipmapped`, sRGB-correct) or `Frame::generateMipmaps` on GPU (not on web) | README §"Mipmaps" |
| Samplers | per-shader `TextureSampling`, or `Device::makeSampler(SamplerDescriptor)` with wrap/filter/aniso/compare | README §"Sampling", `GPU/SAMPLERS.md` |
| Shadow maps | sampleable depth, `sampleCompare` (PCF), depth arrays/cubes, `depthBias` | README §"Depth" |
| Storage buffers in vertex/fragment | `Uniform<InputBuffer>` / `StructInputBuffer<T>` readable in draws → **joint matrices, morph deltas, light lists** | README §"Buffers a shader stage reads"; `GPU/Codegen/ShaderMembers.h` |
| Compute | `ComputeProgram`, `ComputePass`, storage textures (writes cube faces as 2D array) → IBL prefiltering | README §"Compute", §"Storage textures" |
| Math | `Maths::Vec2/3/4`, `Maths::Quat`, column-major right-handed `Mat4` ([0,1] depth) with `lookAt`, `perspective`, `inverted`, `transposed`, `fromTRS`, `decompose`; GPU-layout-compatible | `eacp/Lib/eacp/Core/Maths/` |
| Input | `mouseDragged`, `mouseWheel` (+ scroll phase), magnify gesture, touch, `GameInput` gamepads | `Graphics/View/View.h` |
| File in | `View::filesDropped`, `chooseFileAsync(FilePickerOptions)` (desktop and web), `MemoryMappedFile`, `FileWatcher` | `Graphics/View/View.h`, `Core/App/App.h`, `Core/Utils/` |
| Images | `Graphics::Image` decodes PNG/JPEG to 8-bit RGBA; `ImageDecodeOptions::rawData` gives identical, unconverted bytes on every platform. Lives in `eacp-graphics` | `Graphics/Image/Image.h` |
| Threads | `ThreadPool`, `TaskGroup`, `Async<T>`, `callAsync`; GPU objects are main-thread (owning thread) only | `Docs/Toolbox.md` §Threads, GPU README intro |
| Offscreen/readback | `View::renderToImage`, `Texture::read`, `OffscreenTarget` | `Graphics/View/View.h`, `GPU/Frame/Frame.h` |
| Test helpers | `eacp-test-support`: `Pixels.h` tolerant compares, GPU readback, `Gate`, `LogCapture` | `eacp/Lib/eacp/TestSupport/` |
| JSON | Miro reflection (`MIRO_REFLECT`, `fromJSON`) | `Docs/Toolbox.md` §Miro |
| UI | `UI::GPUComponent`, widget gallery (for inspector panels) | `Lib/eacp/UI/README.md` |
| Web | Emscripten + WebGPU, `eacp_add_app` builds a web executable too | `Docs/Web.md` |

Constraints that shape the design: the drawable is `BGRA8Unorm`, not sRGB, so
lighting renders to `RGBA16Float` and a final pass tonemaps and encodes sRGB. The
EDSL has no `inverse`, so normal matrices are computed on the CPU. On the web there
is no GPU mip generation and threads exist only in `THREADS` apps.

### 3D demos/prior art to crib from

- `eacp/Apps/GPU/CubeMap/Main.cpp`: UV-sphere mesh, CPU `Mat4` camera, cube sampling, skybox, MSAA, `--check` headless verification through `Gallery::runOrCheck` (`Apps/Gallery/HeadlessCheck.h`).
- `eacp/Apps/GPU/Teapot`, `Maze`, `StencilShadows`, `DepthSampling`, `Instancing`.
- `~/Code/PhysicsGame/Lib/JoltEditor/Renderer/`: `OrbitCamera`/`ChaseCamera` (`Camera.h`), lit EDSL shader with model + normal matrices (`LitShader.h`), the multi-mesh draw loop `pass.bind(program, mesh.vertices); pass.drawIndexed(...)` (`SceneRenderer.cpp:570`), instanced forests.
- `~/Code/LSEngine/Lib/LSEngine/Editor3D/`: 3D editor viewport, gizmo, bounds tree.
- `~/Code/dhewm3/neo/renderer/RenderBackend_Eacp.cpp`, `~/Code/QuakeEACP/code/renderergl2/eacp/tr_rhi_eacp.cpp`: full game renderers on eacp, the stress-test reference for hand-written shaders.
- None of them loads a model file: there is **no glTF/OBJ prior art** in `~/Code`.

---

## 2. Principles and repo layout

- **CPU side is GPU-free and unit-testable everywhere.** Parsing, the scene model,
  animation sampling and skinning palettes link `eacp-core` only, as
  `blender-support` does, so tests run on Linux/web lanes without a device.
- **The GPU side is a separate target** that turns a `Model` into GPU resources and draws it.
- Follow eacp style: C++20, Allman, 85 columns, RAII, `Vector`/`Array` from
  ea_data_structures, `std::function` members with no-op defaults, `Strings::format`,
  `Thread`/`ThreadPool` and never raw `std::thread`, no `<mutex>` in public headers.
- One responsibility per file. Names over comments.

```
Lib/BlenderSupport/          blender-support          (eacp-core; + cgltf, stb_image, mikktspace PRIVATE)
  Model/      Model.h, Mesh.h, Material.h, Node.h, Skin.h, Animation.h, Light.h, Camera.h
  Import/     GltfImporter.{h,cpp}, ObjImporter (later), ImageDecode.{h,cpp}, Tangents.cpp
  Maths/      Bounds.h
  Animation/  Sampler.cpp (step/linear/cubic), Pose.cpp, SkinPalette.cpp, Morph.cpp
Lib/BlenderSupportRender/    blender-support-render   (eacp-gpu)
  GpuModel.{h,cpp}           buffers/textures/samplers per Model
  Shaders/                   PbrShader.h, SkyShader.h, ToneMapShader.h, ShadowShader.h, IblKernels.h
  Renderer.{h,cpp}           frame graph: shadow → opaque → sky → transparent → tonemap
  Environment.{h,cpp}        equirect → cube, irradiance SH, prefiltered specular, BRDF LUT
  OrbitCamera.{h,cpp}
Apps/        Viewer, MaterialShowcase, AnimatedCharacter, LitScene, LiveLink (see §7)
Tests/       loader, animation, math, render (golden) tests (NanoTest)
Assets/      small own Blender-made test files + LICENSE/ATTRIBUTION
Tools/blender/  export_gltf.py, eacp_live_link addon, batch re-export script
```

The CPU library exposes glTF import, model types, bounds and format detection through
`BlenderSupport.h`. The initial RGBA8 decoder lives in `Import/ImageDecode.h`.
The Viewer still draws a triangle. Phase 2 adds the separate
`blender-support-render` target in `Lib/BlenderSupportRender/` (namespace
`BlenderSupport::Render`). New test files go into `BlenderSupportTests`, plus a separate
`BlenderSupportRenderTests` for device tests.

---

## 3. Format strategy

**Primary: glTF 2.0 (`.glb` preferred, `.gltf` + `.bin` + images supported).** It is
Blender's built-in exporter (io_scene_gltf2, on by default), covers PBR
metallic-roughness, hierarchy, cameras, KHR_lights_punctual, skins, animations and
morph targets, and is Y-up, metres, CCW-front, which matches eacp's `Mat4`
and culling conventions directly.

### Loader library: recommend **cgltf**

| | cgltf | fastgltf | tinygltf |
| --- | --- | --- | --- |
| Shape | single C header, MIT | C++17/20 lib + simdjson | single C++ header + nlohmann/json + stb |
| Fits eacp style | Yes: same CPM `DOWNLOAD_ONLY` pattern eacp uses for stb (`eacp/CMake/FindStb.cmake`) | Heavier dependency chain | Drags in its own JSON + stb copies (symbol clashes with eacp's stb on Linux/web) |
| glb, data URIs, accessor unpacking, sparse, `cgltf_validate` | yes | yes | yes |
| Speed | fine for app-sized files | fastest | slowest |
| Extensions | KHR_lights_punctual, materials_* (emissive_strength, transmission, ior, specular, clearcoat, sheen, volume, unlit), texture_transform, mesh_quantization, meshopt (data only), variants | similar | fewer |

cgltf is wrapped behind `GltfImporter` so nothing outside `Import/` sees a cgltf type,
and swapping in fastgltf later is contained. An alternative is a hand-written parser
over Miro reflection (`Docs/Toolbox.md` says JSON goes through Miro), but glTF's
accessor, sparse and buffer-view rules are where loaders go wrong, so it's not
worth it. Note the decision in the repo's CLAUDE.md as the one exception to "JSON via Miro".

### Other formats

- **`.blend` directly: no.** It's an undocumented, version-specific DNA dump, and
  materials are node graphs that don't map to anything without Blender's own
  evaluation. Instead, **open `.blend` by delegating to Blender**: if a `blender`
  binary is found, run `blender -b file.blend --python Tools/blender/export_gltf.py -- out.glb`
  through `eacp::Processes` (`Core/Process/Process.h`) and load the result. Desktop
  only. Phase 7.
- **OBJ (+MTL): optional, late.** Static meshes only. Use tinyobjloader (MIT,
  single header) or a small own parser. Useful for test fixtures and legacy assets.
- **Not supported at first:** `KHR_draco_mesh_compression` (Blender's exporter offers
  Draco, so the export preset turns it off), `EXT_texture_webp` (preset exports PNG/JPEG),
  `KHR_texture_basisu`/KTX2. Each is reported as an "unsupported required extension"
  error, not a crash. Later options: meshoptimizer decoder (small), Draco decoder (large),
  libwebp, KTX-Software/basisu transcoder.

### Image decoding

Own `ImageDecode` in `blender-support` over **stb_image**, compiled in one TU with
`STB_IMAGE_STATIC` + `STB_IMAGE_IMPLEMENTATION`, because eacp already compiles
non-static stb implementations into `eacp-graphics` on Linux and the web and a second
non-static copy would clash at link time. eacp's `Graphics::Image` lives in
`eacp-graphics`, which the GPU-free loader doesn't link, and decodes 8-bit only; own
stb also gives 16-bit PNG and `.hdr` (`stbi_loadf`) for environments. EXR (tinyexr)
comes later if wanted. Colour textures go to `RGBA8UnormSrgb`, data textures to `RGBA8Unorm`.

Mip chains: eacp's CPU `mipmapped` path (identical on all backends, sRGB-correct),
uploaded on the main thread. Decoding runs on `ThreadPool::shared()`.

---

## 4. Scene/data model (CPU, `blender-support`)

Plain value types, no GPU handles, built to be compared in tests:

- `Model`: `Vector<Mesh>`, `Vector<Material>`, `Vector<TextureRef>`/`Vector<ImageData>`,
  `Vector<Sampler>`, `Vector<Node>`, `Vector<Scene>` (+ default scene), `Vector<Skin>`,
  `Vector<Animation>`, `Vector<Camera>`, `Vector<Light>`, `Bounds`, `Vector<std::string> warnings`.
- `Mesh` → `Vector<Primitive>`: one interleaved `Vertex` stream (position, normal,
  tangent (xyz + sign), uv0, uv1, colour, joints (integer), weights), `Vector<uint32_t>`
  indices (u16 when the count allows), `materialIndex`, `MorphTarget`s (position, normal
  and tangent deltas), local `Bounds`. Topology: triangles, with strips/fans converted. Lines and
  points are kept for debug drawing.
- `Material`: glTF metallic-roughness (base colour factor + texture, metallic/roughness
  factors + texture, normal + scale, occlusion + strength, emissive + factor + strength),
  `alphaMode` (Opaque/Mask/Blend) + cutoff, `doubleSided`, `unlit`, `TextureTransform`
  per slot, texcoord set per slot. Later: clearcoat, transmission, ior, specular, sheen.
- `Node`: name, parent/children, local TRS (or matrix, split with `Mat4::decompose`),
  mesh/skin/camera/light, morph weights. Rotations are `Maths::Quat`; world matrices
  come from `Mat4::fromTRS`.
- `Skin`: joints (node indices), inverse bind matrices, skeleton root.
- `Animation` → channels (node, path T/R/S/weights) + samplers (step/linear/cubic-spline).
- `Light` (KHR_lights_punctual: directional/point/spot, colour, intensity, range, cone
  angles) and `Camera` (perspective/ortho).

Import result: `struct ImportResult { std::optional<Model> model; std::string error; }`.
eacp style reports failure without throwing, like `Image::decode`.

Import pipeline: parse (cgltf) → validate → unpack accessors (normalised ints →
float, sparse applied) → **generate missing data**: flat normals if absent, tangents
by **MikkTSpace** (zlib-licensed, vendored or CPM-fetched; Blender's exporter can export
tangents, but the plan must not depend on it) when a normal map exists → compute
bounds → decode images in parallel → done. Everything here works with no device, on
`ThreadPool` where threads exist and on the main loop on the web (`Platform::hasThreads()`).

Animation runtime (also CPU): `AnimationPlayer` samples channels at time *t*
(step / linear with quaternion slerp / cubic-spline Hermite) into a `Pose` (local TRS
per node + morph weights) → world matrices → skin palette (`world(joint) ×
inverseBind`) per skin. All deterministic and unit-tested against hand-computed values.

---

## 5. Renderer (`blender-support-render`)

**Forward PBR, HDR, linear; no deferred shading, no OIT.** Per frame: (shadow pass) →
opaque + masked (front to back) → sky → blended (back to front, `depthWrite = false`)
→ tonemap pass into the `BGRA8Unorm` drawable with sRGB encode in the shader (ACES-fit
or Khronos PBR Neutral, plus exposure).

- **Geometry:** one `Buffer` vertex + one index buffer per primitive (or one pooled
  buffer per model with `BufferRange`s), drawn with `pass.bind(program, vertices)`,
  `setUniforms`, `bindTextures`, `drawIndexed`, the PhysicsGame pattern. Per-draw
  uniforms: model matrix, normal matrix (CPU inverse-transpose), material factors.
  Mirrored nodes (`Mat4::linearDeterminant() < 0`) flip `frontFace`. Double-sided means `CullMode::None`.
- **Shader variants:** a `PbrShader` (`ShaderProgram`) whose features (normal map,
  emissive, skinning, morph, alpha mask, vertex colour, uv1) are `overrideConstant<Bool>`s,
  and a small cache of prepared instances keyed by feature bits × pipeline state
  (blend, cull, depthWrite). List them in an `EACP_SHADER_SET` so they can be precompiled.
- **BRDF:** glTF spec reference (Cook-Torrance GGX, Smith height-correlated,
  Schlick Fresnel, Lambert diffuse), matched to Khronos glTF-Sample-Viewer for
  comparison renders.
- **Texture slots (16 per program):** baseColor, metallicRoughness (with occlusion
  packed in when the file shares an ORM texture), normal, emissive, occlusion = up to 5.
  IBL: irradiance as 9 SH coefficients in uniforms, prefiltered specular cube, BRDF
  LUT = 2. The rest go to shadow maps (cascades as one `Texture2DArray` depth, point
  lights as cubes). All 16 are used (§11 Phase 8), so the scene copy transmission
  reads is a storage buffer, not a texture.
- **IBL:** load `.hdr` equirect → `RGBA16Float` cube via a render-to-cube-face pass or
  compute (`setOutputTextureAsArray`), prefilter specular per mip level by GGX importance
  sampling (`ColorTarget::level`), project SH on CPU from a small cube readback or
  directly from the equirect, BRDF LUT computed once (or baked as an `RG16Float` asset).
  On the web (no GPU mip generation, no blocking readback outside the nested pump) use CPU
  SH and the same GPU prefilter passes, which need neither.
- **Lights:** KHR_lights_punctual in a `StructInputBuffer<LightRecord>` (count in
  uniforms), Blender-exported intensities converted per the exporter's lighting-mode
  setting (see open questions). A default 3-point rig + environment when the file has none.
- **Skinning:** joint indices as integer vertex inputs; joint matrices in a per-frame
  `StructInputBuffer<Float4x4>`/`InputBuffer` (`read4` ×4) updated through eacp's
  streaming buffers (README §"Writing a buffer the GPU may be reading"). Vertex shader
  blends 4 influences.
- **Morph targets:** deltas in an `InputBuffer` indexed by `vertexId()` × target count, weights
  in uniforms (cap 8 active). GPU skinning first. Compute pre-skinning later if
  profiling asks for it.
- **Alpha:** Mask = `discard` below cutoff. Blend = sorted per primitive by view depth.
- **Shadows (later):** directional light cascaded shadow maps into a depth `TwoDArray`,
  spot and point shadows, `depthBias`, `sampleCompare` PCF (README §"Depth").
- **Picking/debug:** bounds, normals and skeleton line overlay, wireframe toggle (line
  topology pass). UI panel via `UI::GPUComponent` + eacp widgets.
- **Camera:** `OrbitCamera` (adapted from PhysicsGame `Camera.h`): drag = orbit,
  shift-drag/middle = pan, wheel/magnify = dolly, double-click = frame bounds; glTF cameras
  selectable; reversed-Z infinite projection (`Mat4::perspectiveReversedZ`).
- **Threading:** GPU objects are created and drawn on the main thread (eacp rule);
  only decode/import runs on workers and the result is handed back with `callAsync`.

---

## 6. Blender-side tooling (`Tools/blender/`)

- `export_gltf.py`: headless, pinned export settings (`.glb`, +Y up, apply modifiers,
  tangents on, Draco off, images PNG/JPEG not WebP, lighting mode chosen per §13 Q3,
  animations as actions/NLA tracks, shape keys on, selected-only optional). Run as
  `blender -b in.blend --python export_gltf.py -- out.glb`.
- `rebuild_assets.py`: re-exports every `Assets/src/*.blend` → `Assets/*.glb`, so test
  assets are reproducible and reviewable, after building any missing source `.blend`
  from its script (`make_two_bone_rig.py` → `TwoBoneRig.blend`; `--regenerate` rebuilds
  them all). Run as `python3 Tools/blender/rebuild_assets.py [--blender <path>]` where
  Blender is installed (the MacBook, studio and win, §13 Q4). Each export records
  `asset.extras.blenderVersion`.
- `measure_live_link.py --viewer <Viewer>`: times save-in-Blender → Viewer reload end to
  end (headless Blender + add-on + `live_link_saves.py`, `Viewer --check-live-link`);
  the ctest `Viewer.liveLinkBlender`.
- `eacp_live_link` add-on (Phase 7): a panel button / on-save handler that exports to a
  watched folder. The Viewer's eacp `FileWatcher` reloads the model and keeps the camera.
  No socket protocol needed. An HTTP push through eacp `Network` is a possible later step.
- Python is tested by running the export on sample `.blend`s in CI-like scripts on studio
  and loading the result with the C++ loader tests.

---

## 7. Demos (`Apps/`)

Each is an `eacp_add_app` target (as `Viewer` is), with a `--check` headless mode in
the style of `eacp/Apps/Gallery/HeadlessCheck.h`, which renders known frames and
prints/compares measurements so the demos double as integration tests.

1. **Viewer**: open via file picker (`chooseFileAsync`), drag and drop (`filesDropped`) or
   command line. Orbit camera, frame-to-fit, scene/node tree, toggle wireframe/normals/
   bounds, environment picker, exposure, MSAA. Grows across phases.
2. **MaterialShowcase**: grid of spheres sweeping metallic × roughness, a gallery
   sweeping each implemented KHR_materials_* extension, and any models opened
   (`N` steps through them), environment switch. Validates the BRDF.
3. **AnimatedCharacter**: skinned + morphing character (Khronos `Fox`, `CesiumMan`,
   `RiggedFigure`, a Blender-made rig), clip list, play/pause/scrub/speed, crossfade
   between two clips, skeleton overlay.
4. **LitScene**: Blender-built room with KHR punctual lights (point/spot/directional),
   emissive, shadows (Phase 6), glTF camera fly-through.
5. **LiveLink**: Viewer + file watcher + the Blender add-on. Edit in Blender, see it in eacp.
6. **Web build**: Viewer and MaterialShowcase as `eacp_add_app` web executables, opening
   files through the web file picker and canvas drops.

---

## 8. Test assets and licensing

- **Own assets** (`Assets/src/*.blend` + exported `.glb`, CC0, made for this repo):
  cube with UV-checker, mirrored/negative-scale node, multi-material mesh, normal-mapped
  plane, alpha mask/blend quads, a two-bone rig with one action, shape-key face, lights +
  camera scene, an empty-hierarchy scene. Small (KB-scale), committed.
- **Khronos glTF-Sample-Assets** (`github.com/KhronosGroup/glTF-Sample-Assets`):
  per-model licences (mostly CC0 / CC-BY 4.0, a few with other terms). **Don't vendor
  the repo.** Fetch a pinned list of individual models at configure time
  (`file(DOWNLOAD … EXPECTED_HASH)` or CPM `DOWNLOAD_ONLY` of a pinned commit with sparse
  selection), behind an option `BLENDER_SUPPORT_FETCH_SAMPLE_ASSETS` (default ON for
  tests). Keep `Assets/ATTRIBUTION.md` generated from each model's `LICENSE.md`.
  Allow-list only CC0/CC-BY models. Candidates: Box, BoxTextured, Duck, Avocado,
  DamagedHelmet, FlightHelmet, MetalRoughSpheres, NormalTangentMirrorTest,
  AlphaBlendModeTest, TextureTransformTest, VertexColorTest, SimpleSkin, RiggedSimple,
  CesiumMan, Fox, AnimatedMorphCube, MorphStressTest, LightsPunctualLamp, Sponza (perf).
- **HDR environments:** a few CC0 Poly Haven `.hdr` files (1k/2k), fetched the same way.
- Malformed-input corpus (truncated glb, bad accessor bounds, missing buffer) generated in
  tests, never downloaded.

---

## 9. Testing strategy

- **Unit (NanoTest, no device, every lane incl. web/node):** glTF parse of each own
  asset with exact expected counts/values. Accessor unpacking (normalised ints, sparse,
  strides). Data URI / glb / external-file resolution. Error paths (no crash, error
  string). Tangent generation vs reference. Node TRS import. Animation sampling
  (step/linear/cubic) against hand values. Skin palette. Morph blending. Bounds. Light/camera import.
- **Sample-asset conformance:** load every allow-listed Khronos model and assert no
  errors and sane bounds, plus a few spot values per model.
- **Render tests (need a device, self-skip without one, as eacp's GPU tests do):** render
  fixed camera/scene into an offscreen `RGBA8` target (`renderTarget` texture or
  `View::renderToImage`), read back, compare to golden PNGs **per backend family** with a
  tolerance (mean/max channel error and % pixels over threshold), and write a diff image on
  failure. Readback and tolerant compares come from `eacp-test-support`. Start with
  structural checks that need no goldens (centre pixel is lit, background where
  expected, the mirrored node isn't culled, the alpha-mask hole is transparent), then
  add goldens once output stabilises.
- **Demo `--check` modes** run in CI as smoke tests.
- **Cross-check vs Khronos glTF-Sample-Viewer** manually for BRDF/IBL correctness at
  milestones (screenshots in PR descriptions).

---

## 10. Build matrix and CI

Never build or test on this MacBook. Remote machines, per the global instructions:

| Lane | Machine | Notes |
| --- | --- | --- |
| macOS / Metal | `studio` | `~/Code/EACPBlenderSupport`, tmux for long jobs. Likely Blender host |
| Linux / Vulkan, aarch64 (Fedora Asahi, 16K pages) | `linux` | gcc 16 + clang 23. Honeykrisp Vulkan for render tests |
| Windows / D3D12 | `win` builds (`C:\Code`, `C:\Build`, `rjob -VsDev`); **`win-desktop` runs render tests** | session 0 has no compositor. FrameTiming/GPUComponent known flaky on HW GPU, `EACP_D3D12_WARP=1` fallback |
| Web / WebGPU | `studio` (Homebrew emscripten, `/opt/homebrew/bin/emcc`; node 26 at `/opt/homebrew/opt/node/bin/node`; Chrome) | node unit tests + headless Chrome render smoke |

**Web lane.** `emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Debug
-DEACP_UNITY_BUILD=OFF`, `cmake --build build-web`,
`ctest --test-dir build-web --output-on-failure`. `Tests/CMakeLists.txt` follows
eacp's own web registration: both suites link `eacp_web_link_options(... NODE_FILESYSTEM)`
(node's real file system, so the asset paths resolve) and are listed per group by
`eacp_web_discover_tests`, the whole-suite entries ignored through `CTestCustom.cmake`.
`BlenderSupportTests` runs in full under node; `BlenderSupportRenderTests` stands
down there (node has no WebGPU device). `ViewerHeadless`, `MaterialShowcaseHeadless`
and `AnimatedCharacterHeadless` (`eacp_web_add_app_tests(<app> RUN_FOR 3)`) run each
app for 3 s in headless Chrome with WebGPU and pass when it presented frames that
are more than one colour and printed no `WebGPU:` error or abort; Chrome is found
into `EACP_WEB_CHROME`. By hand: `cmake --build build-web --target Viewer-run` opens
`Apps/Viewer/Viewer.html` (single-file `.js`, works from `file://` or any static host).
The apps take files by `O` (the browser's chooser, several files at once so a `.gltf`
comes with its `.bin` and images) and by drops on the canvas; picked and dropped files
are copies in the page's in-memory file system. Not on the web: the `--check` modes
and the render/golden suites, which read back (needs eacp's nested pump on `main()`'s
stack) and read assets and goldens from the host's disk.

**Goldens in a browser.** `GoldenPage` (`Tests/GoldenPage.cpp` + `GoldenPage.js`, a
`--pre-js`) draws one golden scene (`Tests/GoldenScenes.{h,cpp}`, the scene list the
desktop `Golden/*` and `ExtensionGolden/*` tests render too) in its canvas, at the
golden's pixel size whatever `devicePixelRatio` is, reads the 30th frame back
through a 2D canvas in a microtask of the frame that drew it (no nested pump), and
compares it with the embedded `Goldens/{metal,vulkan,d3d12}` by the suite's
tolerance; the Metal golden decides the exit code (`--family`). `--dump` prints
the frame as a PNG data URL. The ctest entries `WebGolden.<scene>` run it in
headless Chrome, all 13 enabled. Other browsers: `node Tools/web/golden_browsers.mjs
build-web/Tests/GoldenPage.js --browser Firefox --out <dir>` serves the page, runs
every scene in one tab (an iframe each), saves the frames and prints a summary;
`--no-open` prints the URL to open by hand. Safari needs an unlocked, visible
screen (below). `BLENDER_SUPPORT_DRAWN_ENVIRONMENT_MIPS=1` makes the desktop
golden scenes build the environment mips as the web does (the renderer's own
box-filter passes instead of `generateMipmaps`).

- Code reaches boxes by `git push <host>:<path> HEAD:refs/heads/wip`. Check the box's
  `git status` first.
- Configure: `cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DEACP_UNITY_BUILD=OFF`,
  warnings as errors in CI like eacp (`CMAKE_COMPILE_WARNING_AS_ERROR=ON`,
  `EACP_SHADER_WARNINGS_AS_ERRORS=1`).
- GitHub Actions later, mirroring eacp's `build.yml` lanes (macOS, Windows MSVC, Linux
  clang with lavapipe + headless Weston, web). Cache CPM sources.
- **When an eacp change is needed:** stage a workspace with the `workspace` skill
  (sibling checkouts `eacp/` + `EACPBlenderSupport/` under one folder, master
  CMakeLists with `CPM_eacp_SOURCE` pointing at the sibling), configure **from the
  workspace root only**, commit inside each checkout, and land the eacp PR first.
- Tests: `ctest` runs `BlenderSupportTests` (NanoTest, grouped by prefix).
- **Box checkouts (2026-12-16):** studio `~/Code/EACPBlenderSupport` and win
  `C:\Code\EACPBlenderSupport` were plain non-git copies; both are now git
  checkouts on `wip` (win's three differing old files backed up to
  `C:\Jobs\bs-presnapshot-backup\`). On linux `~/Code/EACPBlenderSupport` is a
  non-git copy left alone; the git checkout is `~/Code/eacpblendersupport`.
- **CPM caches (2026-12-16):** the stale caches (eacp 1ce5e7a on linux, an old
  ea_data_structures on studio) were deleted on studio, linux, win and the
  MacBook, so plain configures fetch current eacp develop and the
  `CPM_eacp_SOURCE`/`CPM_SOURCE_CACHE=OFF` workarounds are gone.
  `mbp-win-arm` and `orchestrator` weren't reachable and keep their caches;
  clear them before building there.

---

## 11. Milestones

### Phase 0: dependencies
- [x] Track eacp’s `develop` branch
- [x] Fetch cgltf, stb (static), mikktspace via CPM. Dependency notes in README
- **Accept:** clean configure+build+ctest on all three boxes.

### Phase 1: CPU glTF loader
- [x] CPU `Model` types
- [x] `GltfImporter` (glb/gltf/data URIs/external files), accessor unpack, sparse
- [x] Normal/tangent generation, bounds, error reporting, unsupported-extension reporting
- [x] Decode RGBA8 from memory with static stb and preserve straight alpha
- [x] sRGB vs data flags per texture use, parallel decode with main-loop fallback
- [x] `Bounds` maths + tests
- [x] Khronos allow-list fetch and tests (Box, Avocado)
- [x] Own asset set v1 + `export_gltf.py`
- **Accept:** all unit tests pass on 3 desktop lanes + web/node. Every allow-listed
  Khronos static model loads with zero errors. Fuzz-ish malformed corpus never crashes.

### Phase 2: first pixels, static viewer
- [x] `GpuModel` upload (buffers, sRGB/linear textures + mips, samplers from glTF)
- [x] Unlit → simple lit shader, depth, MSAA, back-face culling + mirrored nodes, double-sided
- [x] `OrbitCamera`, frame-to-fit, open via picker / drag-drop / argv
- [x] Viewer `--check` + structural render tests
- **Accept:** DamagedHelmet, Duck, own multi-material + mirrored assets render correctly
  on Metal, D3D12 (win-desktop), Vulkan. Render tests pass.

### Phase 3: PBR + IBL + tonemapping
- [x] HDR target + tonemap/sRGB pass, exposure
- [x] Metallic-roughness BRDF, normal/occlusion/emissive maps, texture transform, uv1
- [x] Alpha mask/blend with sorting
- [x] Environment: `.hdr` → cube, SH irradiance, prefiltered specular, BRDF LUT, sky
- [x] Punctual lights from file + default rig
- [x] MaterialShowcase demo, first golden images
- **Accept:** MetalRoughSpheres, NormalTangentMirrorTest, AlphaBlendModeTest,
  TextureTransformTest match glTF-Sample-Viewer visually.

### Phase 4: animation
- [x] `AnimationPlayer` (T/R/S, step/linear/cubic), node hierarchy update
- [x] GPU skinning via storage buffer, morph targets
- [x] AnimatedCharacter demo (clip list, scrub, crossfade, skeleton overlay)
- **Accept:** SimpleSkin, RiggedSimple, CesiumMan, Fox, AnimatedMorphCube,
  MorphStressTest animate correctly. A Blender-made rig round-trips. Sampling tests exact.
  *Status:* the six Khronos samples animate on Metal, Vulkan and D3D12
  (`AnimatedRender/*` tests and `AnimatedCharacter --check`, which keep every
  frame inside the pose's CPU-skinned bounds; frames inspected by eye).
  MorphStressTest's "Pulse" moves all eight blocks at once. The Blender-made
  rig round-trips: `Assets/TwoBoneRig.glb` (CC0, from `Assets/src/TwoBoneRig.blend`,
  built by `Tools/blender/make_two_bone_rig.py` in Blender 5.3.1) has one skin
  with two joints and one action, "Bend". `OwnAssets/twoBoneRig` checks the
  skin, the clip and the CPU-skinned bounds through the clip (upright at both
  ends, folded at the middle), and `AnimatedRender/twoBoneRigAnimates` and the
  ctest `AnimatedCharacter.twoBoneRig` (`AnimatedCharacter --check`) render it
  inside those bounds on Metal, Vulkan and D3D12.

### Phase 5: web
- [x] Viewer + MaterialShowcase as web executables
- [x] CPU paths for mips/SH, no blocking readback in render
- **Accept:** runs in Chrome with WebGPU, opening files by picker and drop. Node unit
  tests green.
  *Status:* all three apps build as `eacp_add_app` web executables with no web branch
  and pass their headless-Chrome smoke entries; the node suite is green (one entry
  per group). Model textures get eacp's CPU mip chain (`mipmapped` uploads build it
  on every backend). SH irradiance was already projected on the CPU from the equirect.
  Where `supportsMipGeneration(RGBA16Float)` is false (the web) the environment cube
  draws every level from the equirect's CPU-built chain instead of `generateMipmaps`
  (`EnvironmentSettings::useGpuMipGeneration`, checked against the GPU path by
  `EnvironmentDevice/drawnCubeMipsMatchGeneratedOnes`), and the GPU prefilter and
  BRDF LUT passes run unchanged; nothing in a frame reads back. `LightRecord::type`
  became `kind`: `type` is a WGSL reserved word and eacp's WGSL emitter asserts on it.
  Checked by hand in Chrome on macOS: fallback cube, a multi-file `.gltf` drop
  (TextureTransformTest with `.bin` and PNGs), `.glb` through the chooser, `.hdr`
  drops in both apps, orbit. The drops and the chooser were synthesised
  (`DataTransfer` events, a stand-in `showPicker`); a real desktop drag and the
  native chooser dialog are untried. Still open: render/golden tests in a page
  (they need the nested pump and assets/goldens served to the page), Firefox/Safari.
  *Status (2026-12-16):* the web lane is green on main again. Since Phase 6 every
  headless-Chrome smoke had failed: eacp's WebGPU backend (`WebGPUContext-Web.cpp`,
  `isComparedThrough`/`isSampledThrough`) matched texture/sampler pairs by
  substring, so `textureSampleCompareLevel(texture12, sampler12` marked `sampler1`
  as a comparison sampler and every PBR pipeline was refused. The fix, a
  whole-identifier match (`containsWhole`), is merged into eacp develop as
  [eacp#518](https://github.com/eyalamirmusic/eacp/pull/518) (4988169). The
  `web-checks` branch (merged into main) adds a Viewer `--shadows` flag and `S`
  key, embeds `LitRoom.glb` for the web LitScene, and 14 new headless entries
  (SimpleInstancing, the 8 KHR_materials samples, LitRoom, four with
  `--shadows`). A fresh configure of main (2f5c7f9) on studio fetching eacp
  develop at 4988169 passes the web ctest 61/61 (43 node entries, 18
  headless-Chrome smokes). Unchecked: visual correctness in the browser against
  the desktop goldens, Firefox/Safari, a real drag-drop and the native chooser.
  *Status (browser goldens, 2026-12-16, branch `web-visual-checks`):* the 13
  golden scenes render in the page through `GoldenPage` (§10). On studio,
  headless Chrome 159 and Firefox 162 (windowed; headless Firefox gets no
  adapter) give the same frames (max 1 step apart) and match Metal, Vulkan and
  D3D12 in 10 of 13 scenes (MaterialGridDirectOnly and UnlitTest exactly; the
  rest mean ≤ 0.8, max ≤ 39). MaterialGridStudio (mean 0.94, max 66, 1.25%
  over), ClearCoatTest (mean 1.52, 0.43% over) and IORTestGrid (mean 4.6,
  4.0% over; the floor 7.5 steps darker) fail, and none of it is the browser:
  Metal with `BLENDER_SUPPORT_DRAWN_ENVIRONMENT_MIPS=1` reproduces every web
  number, and the Chrome frames to within one step. The cause is the web's
  environment cube, whose levels are drawn from the equirect's CPU mip chain
  where the desktop box-filters them with `generateMipmaps`
  (`supportsMipGeneration(RGBA16Float)` is false on WebGPU); the GGX prefilter
  reads those levels, so glossy reflections of the studio's bright panels and
  the IOR floor come out different. `EnvironmentDevice/drawnCubeMipsMatchGeneratedOnes`
  passes only because its smooth test equirect hides it. Safari 27.2 is
  untested: studio's screen was locked, and with it the page's frames never
  came (Firefox ran through the same lock).
  *Fixed (same branch):* without GPU mip generation the environment cube's
  levels are now box-filtered on the GPU, level by level, by
  `CubeDownsampleShader` (one linear sample at each texel's centre, the corner
  of the four texels above). A pass cannot sample the cube it renders into, so
  a second cube with the same chain (`mipPartner`) is built beside it, each
  level of each cube drawn from the other's level above. The shader is in the
  shader set and `everyRendererShaderIsPrecompiled`. `drawnCubeMipsMatchGeneratedOnes`
  now bakes a dim equirect with small HDR patches and checks every level
  against `generateMipmaps` within 1%; the old path fails it at levels 1 to 5.
  Results: all 13 `WebGolden.*` enabled and the web ctest 77/77 on studio;
  headless Chrome and Firefox both match every Metal golden at mean 0.000,
  max ≤ 1; desktop goldens with `BLENDER_SUPPORT_DRAWN_ENVIRONMENT_MIPS=1` are
  max 0 on Metal; the render suite is 109/109 on studio, linux and
  win-desktop with every golden unchanged.

### Phase 6: shadows and the LitScene
- [x] Directional CSM (depth array + `sampleCompare` PCF + `depthBias`), spot and
  point-light cube shadows
- [x] LitScene demo with lights, emissive and camera fly-through
- [x] Blender-authored LitRoom
- **Accept:** stable, acne-free shadows on all backends.
  *Status:* `RenderOptions::shadows` (off by default, so every existing golden is
  unchanged) and `PunctualLight::castsShadows` (the default rig's key light casts,
  fill and rim don't). Budget per frame: one directional light with up to four
  cascades in a depth 2D array, up to four spots in another, one point light in a
  depth cube (no cube arrays); lights past the budget stay unshadowed. Casters
  draw with slope-scaled `depthBias` and cull none, skinned/morphed and
  alpha-masked ones included, blended ones skipped. Receivers add a normal
  offset scaled to the texel size and take 3x3 hardware-compare PCF taps (four
  jittered taps in the cube). Cascades fit a sphere around each slice computed from
  the lens alone and snap to whole texels, so they neither resize nor swim as the
  camera turns; their reach defaults to the distance to the scene bounds' farthest
  corner. `SceneCamera` lets the renderer draw through a glTF camera node.
  `Apps/LitScene` flies the room's camera animation (`--check` passes on Metal,
  Vulkan and D3D12). Tests: `Shadows/*` maths (splits, cascade choice, cover,
  texel snapping, rotation stability, cube faces, spot cone, slot budget),
  render tests that each light type darkens the ground under a cube, no acne on a
  lit plane for sun, spot and point lights, and goldens `ShadowedCube` and
  `LitRoom` per backend.
  *LitRoom from Blender (2026-12-16, branch `phase6-litroom`, merged into
  main):* `Tools/blender/make_lit_room.py`
  → `Assets/src/LitRoom.blend` → `Assets/LitRoom.glb` through `rebuild_assets.py`
  (Blender 5.3.1 on the MacBook). Deterministic: full rebuilds are
  byte-identical (the UV sphere is built vertex by vertex because Blender's
  primitive orders its faces nondeterministically). Same names, lights and
  camera as before (Sun 4 lux, WarmLamp point 10 cd, TableSpot 25 cd, LampPanel
  emissive strength 4, FlyThroughCamera 8 s action); two columns replace the box
  pillar; 37.8 KB. The procedural LitRoom is gone from `generate_own_assets.py`.
  The `LitRoom` golden was regenerated on all three backends and reviewed;
  OwnAssets, Shadows, Golden and `LitScene --check` pass on all three. Shadows
  on the web: see Phase 5's 2026-12-16 status (they render since eacp#518;
  browser-visual comparison still unchecked).

### Phase 7: Blender workflow
- [x] `eacp_live_link` add-on + Viewer hot reload via `FileWatcher`
- [x] Open `.blend` through a headless Blender subprocess (`Processes`) when available
- [x] OBJ import (optional)
- **Accept:** save in Blender, Viewer updates in < 2 s with camera preserved.
  *Status:* met, in real Blender 5.3.1 (§13 Q4). On studio, saving in a
  headless Blender with the add-on reloads the Viewer in 228 to 344 ms (mean
  279 ms over 8 saves, the first one 344 ms as it frames a new model) with the
  camera bit-identical and no half-written file ever imported. The add-on's
  save and export take 20 to 50 ms of that; the rest is the Viewer's 100 ms
  poll and 150 ms settle.
  - `LiveModel` (`Live/LiveModel.h`, eacp-core only) wraps a `FileWatcher`
    (100 ms poll, 150 ms settle). Open a model file and it reloads whenever that
    file changes (for `.gltf`/`.obj`, whenever anything in its folder changes).
    Open a folder and it shows whichever model was written there last. A file
    that fails to import, such as one caught half-written, keeps the current
    model and reports the error, and the write that completes it triggers the
    reload. Loading the same path again counts as a reload, so the Viewer keeps
    its camera and clip; a new path frames the camera.
  - The Viewer now opens every model through `LiveModel`, so every opened file
    hot-reloads. `--live-link` watches `<temp>/eacp_live_link`
    (`defaultLiveLinkFolder()`), `--watch <folder|file>` watches any path, and
    `--blender <path>` picks the Blender executable. MaterialShowcase and
    AnimatedCharacter switched to `importModel` (glTF, OBJ, `.blend`).
  - `Tools/blender/eacp_live_link.py` is a single-file legacy add-on with a
    3D-view sidebar panel ("eacp": folder, Export on Save, Selected Only,
    Export button) and a `save_post` handler. It exports with
    `export_gltf.py`'s `export_glb` (found next to the add-on or set in the
    add-on preferences) to `<folder>/.partial/<blend>.glb`, then renames the
    file into place. For one session without installing:
    `blender scene.blend --python Tools/blender/eacp_live_link.py`. Checked in
    Blender 5.3.1 headless, both as an installed add-on (enabled through
    `addon_utils`, export script set in its preferences) and run as a script:
    the `save_post` handler exports on every save (`.partial` left empty, the
    `.glb` renamed into place), the panel's operator exports too, and Python's
    `tempfile.gettempdir()` in Blender matches the Viewer's
    `defaultLiveLinkFolder()`. Nothing in the add-on needed changing.
  - `.blend`: `findBlender` checks, in order, `--blender`, `BLENDER_SUPPORT_BLENDER`,
    `blender` on PATH, then the standard installs (newest version first:
    `/Applications/Blender*.app`, `C:/Program Files/Blender Foundation/Blender*`,
    `/usr/bin`, snap, flatpak, `/opt/blender*`). `importBlend` and
    `importBlendAsync` run `blender -b --factory-startup <blend>
    --python-exit-code 1 --python export_gltf.py -- <tmp>.glb` through
    `Processes` and import the result. `export_gltf.py` is built into the
    library as a string, so it is the one copy of the pinned settings. If Blender
    is missing, the error names the variable and PATH. A `.blend` opened in the
    Viewer is converted off the main thread and re-exported on every save, so
    plain Ctrl+S works even without the add-on.
  - OBJ: `importObj` handles `v`/`vt`/`vn`/`f` (fans, negative indices), vertex
    colours, `o` objects as meshes, `usemtl` batches as primitives, flat normals
    where none are given, and UVs flipped to a top-left origin. MTL support is
    Kd, d/Tr, Ke, Ns (Blender's `(1 - r)^2 * 1000` mapping), Pr, Pm and map_Kd
    (sRGB, shared images).
  - Tests: `LiveModel/*` (rewrite reloads; a half-written file is reported and
    never shown; folder mode; `.mtl` sidecar; missing-then-created; close),
    `BlendImport/*` and `BlenderLocator/*` against `FakeBlender`, a test
    executable that checks it was called like Blender and "exports" a `.glb`
    renamed `.blend`, `ObjImporter/*`, and the ctest `Viewer.hotReload`
    (`Viewer --check-reload A B`). That last one is headless: it overwrites a
    shown copy of A with half of B, then all of B, and checks that the partial
    write was ignored, that the reload arrived in < 2 s with the camera
    bit-identical, and that the frame is lit. Measured write-to-reload:
    293 ms on studio (Metal), 303 ms on linux (Vulkan), 341 ms on win-desktop
    (D3D12). The add-on's export time comes on top of that.
  - Real Blender: `export_gltf.py` ran unchanged in Blender 5.3.1 (every pinned
    exporter option still exists under the same name and enum values). It now
    also writes `asset.extras.blenderVersion` into every `.glb` it exports, as
    §12 asks. `rebuild_assets.py` also honours `BLENDER_SUPPORT_BLENDER`, runs
    the source builders (`make_two_bone_rig.py`) whose `.blend` is missing (all
    of them with `--regenerate`), and exports with `--factory-startup` and
    `--python-exit-code 1`, as `importBlend` does. Exports are deterministic:
    two runs give byte-identical `.glb`s.
  - Real-Blender tests, which pass without checking anything where
    `findBlender` finds no Blender: `RealBlender/importsTheTwoBoneRigBlend`
    (`importBlend` on `Assets/src/TwoBoneRig.blend` gives the committed
    `.glb`'s skin, clip and bounds; 1.2 s on studio) and
    `RealBlender/liveModelReexportsASavedBlend` (a `LiveModel` on a copy of
    it reloads in place when it is saved again). The ctest
    `Viewer.liveLinkBlender` runs `Tools/blender/measure_live_link.py`:
    `Viewer --check-live-link <n> --watch <folder>` (headless; prints the
    wall-clock time of every update and fails on a moved camera or a failed
    import) against a headless Blender with the add-on that saves the scene
    `n + 1` times (`live_link_saves.py`), and fails if any save takes 2 s or
    more to reach the Viewer. Without Blender it exits 77, which ctest
    reports as skipped.
  - Still open: linux has no Blender (§13 Q4: Fedora's 5.3.0 needs
    `sudo dnf install blender`), so the real-Blender tests skip there.
    studio and win have Blender 5.3.1, and `Viewer.liveLinkBlender` passes on
    both. The add-on has not been clicked through in Blender's GUI (panel
    layout, Install from Disk).

### Phase 8: extensions and polish (pick by need)
- [x] KHR_materials_emissive_strength / clearcoat / transmission / ior / specular / unlit
  (real scene-colour transmission merged from `phase8-transmission`, §13 Q6)
- [x] KHR_mesh_quantization, EXT_meshopt_compression. Draco / WebP / KTX2 by demand
- [x] Instanced draws for repeated meshes (EXT_mesh_gpu_instancing)
- [x] Precompiled shader sets, with the D3D12 override variants the renderer
  draws with

*Status:* loader side done. KHR_mesh_quantization: 8/16-bit positions and
texcoords (normalised or not) and signed normalised normals/tangents, also in
morph targets, checked per semantic, quantised directions renormalised; a
quantised file that doesn't declare the extension loads with a warning.
EXT_/KHR_meshopt_compression: decoded at import with meshoptimizer v1.3 (MIT,
decoder sources only) into zeroed storage for the `fallback` buffer, whose
`uri` is never loaded; corrupt or out-of-range data is an error.
EXT_mesh_gpu_instancing: `Node::instances` (TRS; custom attributes ignored with
a warning), counted in model, posed and GPU bounds. Draco, WebP and KTX2 stay
by demand: required → an "Unsupported required extension … not supported"
error, used only → an "Ignored extension" warning. Tested against
Avocado/AnimatedMorphCube glTF-Quantized, MeshoptCubeTest (both variants, no
fallback .bin) and SimpleInstancing. Rendering uses GPU instancing: an
instanced node is one `DrawInstance` whose `InstanceBatch`es hold each
instance's matrix relative to the node (`GpuInstanceTransform`: model columns
plus inverse-transpose columns) in a static vertex buffer, read through
`instanceInput` at slot 1 behind the `hasInstances` override in `PbrShader`
and `ShadowCasterShader` and applied before the node's own uniform matrices,
so an animated node moves its instances with no per-frame upload. Non-instanced
draws bind a one-entry identity buffer and keep their path. One instanced draw
per primitive per batch in the scene pass and every shadow map pass
(SimpleInstancing: 1 draw for 125 instances, was 125). Instances that mirror
(negative determinant) form a second batch drawn with the opposite front face.
Fallbacks: blended primitives draw once per instance so they still sort back
to front; skinned and morphed instanced nodes need none (skinning and morphs
run before the instance matrix). Tests: draw counts, mirrored batches (also
under a mirrored node), and instanced vs per-instance-node renders equal
within golden tolerance, lit and with every shadow map kind. Merged to main in
ef3a06f (no conflicts). The `phase8-instancing` branch passed 36/36 on studio
before the merge; merged main passed ctest 44/44 (one expected skip,
`Viewer.liveLinkBlender`, no Blender on the boxes) plus `LitScene --check` and
`AnimatedCharacter --check` on linux (Vulkan) and win (D3D12 via win-desktop).
The post-merge macOS/Metal run is done: see the materials status below
(merged main 656a1f5 passes on studio too).

*Status (WIP), KHR_materials_*:* the `phase8-materials` branch (WIP commit
426aca4) is merged into main in 2c8fff2. The only conflicts were the
`PbrFeatures` flags, `overrides()` and `Tests/CMakeLists.txt`, resolved by
keeping both sides. On 2026-12-16 merged main 656a1f5 (instancing plus
materials) was built and ctest'd on all three boxes against eacp develop
d4bb144: linux/Vulkan 48/48 (`Viewer.liveLinkBlender` skipped); studio/Metal
and win-desktop/D3D12 pass everything except `ExtensionGolden`, which only
lacked goldens. All four apps' `--check` pass on all three. The 7 Metal and 7
D3D12 `ExtensionGolden` goldens (Attenuation, ClearCoat, EmissiveStrength,
IORTestGrid, Specular, Transmission, Unlit) were generated and reviewed against
Vulkan (no visible differences) and are committed in `Tests/Goldens/metal/`
and `d3d12/`; with them `ExtensionGolden` passes 7/7 on Metal and D3D12.
Implemented: emissive_strength, unlit, ior, specular, clearcoat, transmission and volume.
Transmission samples a copy of the opaque scene (see *Real transmission*
below), and punctual lights pass through it as in glTF-Sample-Viewer, from
in front as well as behind (*Transmission lights* below). Texture slots:
0–4 samplers, 5–9 material maps, 10 specular cube, 11 BRDF LUT, 12–14 shadow
maps, 15 one per-material texture array holding every extension map, resampled
to one size (≤ 2048), always linear/repeat. 8 new CC0/CC-BY Khronos samples
(the Compare* ones are left out because they carry the Khronos logo); Vulkan
goldens for ClearCoat, Specular, Transmission, IORTestGrid, Attenuation,
EmissiveStrength and Unlit, now with Metal and D3D12 ones too. The
ClearCoatTest framing, MaterialShowcase additions and README are done (*Materials
polish* below), and so is real transmission (*Real transmission* below, §13
Q6). FXC warned X3571 ("pow(f, e) will
not work for negative f") 6 times in `PbrShader` on D3D12, which would fail a
Windows build with `EACP_SHADER_WARNINGS_AS_ERRORS=1`. Fixed on branch
`fix-fxc-pow-warnings` (merged into main):
in `PbrShader.h` the sRGB decode in `srgbChannelToLinear` and a new
`schlickWeight` helper (used by `fresnelSchlick` and the environment Fresnel)
take `max(base, 0)`, a mathematical no-op. D3D12 goldens are bit-identical,
ctest passes 48/48 on all three boxes, and win-desktop with
`EACP_SHADER_WARNINGS_AS_ERRORS=1` shows no shader warnings.

*Materials polish (2026-12-16, branch `phase8-materials-polish`, merged into
main):* `ExtensionGolden/
clearCoatTest` renders 256x320 portrait at zoom 0.66 (was 320x240 at 0.55,
which cut off the column labels and the bottom row), so all six rows and both
label sets fit with a small margin. Only the three `ClearCoatTest.png`
goldens changed; the Metal, Vulkan and D3D12 ones were regenerated and look
alike. MaterialShowcase gained a `KHR_materials_*` gallery
(`Apps/MaterialShowcase/ExtensionGallery.*`, procedural, so it works on the
web with no files): seven columns (emissive_strength, unlit, ior, specular,
clearcoat, transmission, volume), five rows sweeping each one's main
parameter from bottom to top. `X` shows it, `G` the grid, `N` steps through
the grid, the gallery and every model given, picked or dropped (several now
at once); `--extensions` starts on it. Both sweeps are framed square on and
closer (0.6 of the bounding-sphere distance). `--check` checks both: every
sphere lit, each column's bottom and top differ, the emission brightens, the
volume reddens; `--save-frames <dir>` writes them. New ctest
`MaterialShowcase.check` and web smoke `MaterialShowcaseExtensionsHeadless`.
README documents the glTF extensions, the material extension limits and the
apps. ctest 50/50 on studio (Metal), linux (Vulkan) and win-desktop (D3D12),
`Viewer.liveLinkBlender` skipped; all four apps' `--check` pass on all three;
web ctest 62/62 on studio.

*Precompiled shader sets (2026-12-16, branch `phase8-shadersets`, merged into
main):*
`Lib/BlenderSupportRender/Shaders/ShaderSet.cpp` lists the 8 shader classes
(PbrShader, ShadowCasterShader, TonemapShader, SkyShader, EquirectToCubeShader,
PrefilterShader, BrdfLutShader, OverlayShader) once each in `EACP_SHADER_SET`,
embedded with `eacp_add_precompiled_shaders(blender-support-render ...)`. One
blob per class covers every override variant on Metal (function constants) and
Vulkan (spec constants). The web is not precompiled (eacp skips it when
cross-compiling). Cost: the tool runs in < 2 s; Viewer grows 562 KB on linux
(SPIR-V) and 127 KB on Windows (defaults only, before the variants below).

*D3D12 override variants (2026-12-16, branch `phase8-d3d12-variants`, merged
into main; the eacp side is
[eacp#519](https://github.com/eyalamirmusic/eacp/pull/519), merged into
develop):* eacp's `ShaderSetDefinition` gains
`visitWithOverrides<Shader>(Vector<OverrideValues>)` (and a graph overload):
the shader at its defaults plus one visit per listed set. The build tool
(`runWithOverrides`, a `ShaderVariantVisitor`) compiles each set as DXBC and
DXIL with its `EACP_OVERRIDE_<id>` defines under
`Precompiled::variantKeyFor(sourceKey, constants)`; Metal and SPIR-V ignore the
sets (their one blob specialises), refused values fail the build everywhere.
`ShaderLibrary-Windows` looks a variant's blobs up before compiling it, and a
declared shader that still compiles a variant logs the defines no set lists.
New `isPrecompiled(OverrideValues)` on `ShaderProgram`/`ComputeProgram` and
`ShaderLibrary::isPrecompiled(PipelineConstants)`. Here: `PbrFeatures` and a new
`ShadowCasterFeatures` moved into header-only `Shaders/ShaderFeatures.h`, and
`Shaders/PrecompiledVariants.h` lists the 29 (now 34, below) PbrShader sets and 1 caster set
(instanced) that the apps' `--check` runs and the full test suite draw with
(harvested by instrumenting `Renderer::shaderFor`/`ShadowRenderer::casterFor`).
`Tests/CMakeLists.txt` now uses `PROJECT_SOURCE_DIR` for asset paths, so the
tests also pass when the project is built from a workspace root. Results:
ctest 48/49 (liveLinkBlender skipped) and all four `--check`s on linux, studio
and win-desktop (D3D12, hardware GPU, `EACP_SHADER_WARNINGS_AS_ERRORS=1`);
`PrecompiledShaders/*` now 5 tests; goldens unchanged. On win-desktop no
variant compiles at run time except the `PrecompiledShaders` group's own
synthetic sets. eacp: GPUCodegenTests 388/387/389 and GPUTests 888/871/896
(linux/studio/win) all pass, with 5 new `ShaderCompiler/*` tests and
`OverrideDevice/aListedSetLoadsItsOwnBinaryOnD3D12`. Cost on Windows: 152
D3D12 blobs, 960 KB (was 127 KB), so about +830 KB; the shader tool still runs
in 3.9 s. No change on linux/macOS. A user model with a feature combination
outside the list still compiles that variant once at run time on D3D12.

*After merging the three branches (2026-12-16, main 67b1ea0, eacp develop
04e703b, which has #519):* the variant list was re-collected on linux the same
way, now also running the Viewer's `--check` on every bundled and Khronos
sample. Transmission adds no value set of its own, but five were missing, from
Avocado, AnimatedMorphCube, MorphStressTest and TransmissionRoughnessTest, so
the list is now 34 PbrShader sets and still 1 caster set. Drawing with
`--shadows` would add 22 more PbrShader sets and 3 caster sets (alpha-masked,
skinned, morphed); they are left out, so a model shown with shadows on in the
Viewer may still compile its variant once at run time on D3D12. Fresh Debug builds of main, eacp fetched from GitHub: ctest
51/52 (`Viewer.liveLinkBlender` skipped), render suite 109/109, and every
app's `--check` (the Viewer on each bundled and sample model) pass on studio
(Metal), linux (Vulkan) and win-desktop (D3D12, built with
`EACP_SHADER_WARNINGS_AS_ERRORS=1`, no shader warnings); web ctest 64/64 on
studio. On win-desktop the only "no shader set lists its override values"
lines are the `PrecompiledShaders` group's 5 deliberate ones.

*Real transmission (2026-12-16, branch `phase8-transmission`, merged into
main):*
as glTF-Sample-Viewer does, `Renderer::render` splits the scene pass when any
drawn material is transmissive (and not unlit): pass 1 draws the opaque and
masked draws without transmission plus the sky (`DepthAction::Keep`), a
compute pass copies the resolved HDR target into a `SceneColourPyramid`
(`Transmission/SceneColour.*`), and pass 2 (`clear = false`,
`DepthAction::Resume`) draws the transmissive draws, then the blended ones,
which sample it. Models without transmission keep the single pass, unchanged.
PbrShader has no texture slot left (0–15 all used), so the pyramid is a
storage buffer (`sceneColour`, an `InputBuffer`) the shader filters itself
(`SceneColourSampling.h`, 8 `readHalf4`s for a trilinear tap): a level table
(first record, width, height per level, as floats) then every level as RGBA16F
halves, level 0 the target scaled down by 1, 2 or 4 to at most 1024 a side, each
next level a 2×2 mean, down to 1×1. Two kernels build it
(`SceneColourBaseKernel`, `SceneColourReduceKernel`, one dispatch per level,
in the shader set). The fragment projects the point where the view ray leaves
the volume (`refract` × thickness × node scale; zero when thin-walled) through
`viewProjection` and reads level `log2(level-0 width) + 10 (r − 1)`, r the
ior-adjusted roughness, which matches Sample-Viewer's lod `10 r` in its
1024-texel framebuffer. Without a copy (the public `drawScene` into a caller's
pass, or the copy failing) `sceneColourInfo.x` is 0 and the old environment
sample stays as the fallback. Volume thickness and attenuation path now
include the node's scale (`length` of the model matrix columns), as
Sample-Viewer does (the AttenuationTest "Node Scale" row now matches its
column). `SceneDraws` reports `transmissiveDraws` and `sceneColourCopied`.
Cost, only for models with transmission: one more render pass (depth stored
and reloaded) and one compute pass of about 10 small dispatches; memory
~0.8 MB at 320×240, ~5.5 MB at 1080p (960×540 base) and the same at 4K.
Tests: `SceneColourLayout/*` (3, no device), `Transmission/*` (4: a red sphere
behind glass shows through, the copy is made only for transmissive draws, rough
glass blurs it, thickness follows node scale), and
`PrecompiledShaders/sceneColourKernelsArePrecompiled`. Goldens changed on
purpose on all three backends: TransmissionTest, IORTestGrid (spheres now show
the refracted checkerboard) and AttenuationTest; the other 10 per backend are
unchanged. Render suite 107/107 on studio, linux and win-desktop; ctest 51/51
on each (`Viewer.liveLinkBlender` skipped); web ctest 63/63 on studio; all
apps' `--check` pass on all three (win with `EACP_SHADER_WARNINGS_AS_ERRORS=1`,
no shader warnings).

*Transmission lights (2026-12-16, branch `phase8-transmission-lights`, merged
into main):* `PbrShader`'s punctual transmission is now glTF-Sample-Viewer's
`getPunctualRadianceTransmission` as its current source has it: the light
direction taken from where the refracted view ray leaves the volume, mirrored
in the surface, a GGX lobe (`D_GGX` × `V_GGX` at the ior-scaled roughness, on
absolute cosines, the half vector falling back to the normal when it
degenerates) times the diffuse colour, volume-attenuated over the ray, then
weighted by the view-angle transmittance `1 − F(n·v)`. The old
"from behind only" gate is gone, so a light in front transmits too: rough
glass lit from the camera's side glows (about a third of the opaque base's
brightness at roughness 0.5), smooth glass barely changes. Shadows: a light
in front of the surface (geometric `n·l > 0`) is shadowed as the surface's
reflected light is, so an occluder between it and the glass also darkens the
light through it; a light behind stays unshadowed, as the glass's own shadow
map would hide it (an opaque object behind the glass blocking the light is
not taken into account). The volume thickness's scale now comes from a new
vertex varying, the lengths of the model matrix times the instance matrix's
axes, so `EXT_mesh_gpu_instancing` instance scale counts as node scale does
(for non-instanced draws it equals the old `length(modelMatrix[i])`). The
8K note: the scene-colour base factor stops at 4, so an 8K target's level 0
is 1920 or 2048 wide instead of ≤ 1024, but it still averages every target
texel (4×4) and the level pick uses its real width, so the blur is right and
only memory grows (~22 MB at 8K); left as is. Tests:
`Transmission/thicknessFollowsInstanceScale` (instance scale 3 and node 1.5
× instance 2 match node scale 3 within 0.02 redness),
`Transmission/lightInFrontShinesThroughRoughGlass`,
`Transmission/lightBehindShinesThroughSmoothGlass`,
`Transmission/occluderShadowsTheLightThroughGlass` (shadows on, a sun
straight above rough glass: an opaque ball above it, out of view, darkens the
glass's upper half, the side facing the sun, while the lower half, which sees
the sun from behind, keeps glowing); and
`MaterialExtensionRender/transmissionHidesTheBase` now expects the front sun
to pass through (less than half the opaque red, still clearly red) instead of
nothing. Goldens: TransmissionTest (26 pixels at the spheres' highlights,
max 109 steps) and IORTestGrid (max 7) regenerated on all three backends;
the new ones match across backends as the old ones did. AttenuationTest
differs by at most 1 step and was kept; every other golden is unchanged.
`PrecompiledVariants.h` gains two PbrShader sets, drawn by the new tests
(instanced transmission + volume; shadowed transmission): 36 sets. Results:
ctest 51/52 (`Viewer.liveLinkBlender` skipped), render suite 112/112 (113/113
with the occluder test, rerun on all three boxes), all apps'
`--check` (the Viewer on 33 bundled and sample models) on studio (Metal),
linux (Vulkan) and win-desktop (D3D12, built with
`EACP_SHADER_WARNINGS_AS_ERRORS=1`, no warnings; only the `PrecompiledShaders`
group's 5 "no shader set lists its override values" lines); web ctest 64/64
on studio. eacp develop 04e703b.

### Housekeeping and loose ends
- Blender 5.3.1 is on the MacBook, studio and win (§13 Q4). linux has none
  and still skips the real-Blender tests. Installing it there needs
  `sudo dnf install blender`, which gives Fedora's 5.3.0. mbp-win-arm also
  has none.
- The live-link add-on has not been clicked through in Blender's GUI yet.
- Merged into main on 2026-12-16: the 14 Metal/D3D12 `ExtensionGolden`
  goldens and branches `fix-fxc-pow-warnings`, `phase8-shadersets`,
  `phase6-litroom` and `web-checks`; their worktrees are removed. Later the
  same day: `phase8-materials-polish`, `phase8-transmission` and
  `phase8-d3d12-variants`; their worktrees and the `~/Code/BlenderD3D12Workspace`
  workspace are removed too. Then `phase8-transmission-lights` and
  `web-visual-checks`, worktrees removed; merged main passes ctest 51/52
  (`Viewer.liveLinkBlender` skipped), the render suite 113/113 and every
  app's `--check` (the Viewer on 33 models) on studio (Metal), linux (Vulkan)
  and win-desktop (D3D12, `EACP_SHADER_WARNINGS_AS_ERRORS=1`, only the
  `PrecompiledShaders` group's 5 "no shader set lists" lines), and the web
  ctest 77/77 on studio.
- The web lane is green on main: eacp's WebGPU sampler fix
  ([eacp#518](https://github.com/eyalamirmusic/eacp/pull/518)) is merged into
  develop, and the web ctest passes 77/77 on studio, shadows, instancing, the
  material extensions, `MaterialShowcaseExtensionsHeadless` and the 13
  `WebGolden.*` entries included.
- Browser goldens (branch `web-visual-checks`, merged into main): `GoldenPage`,
  the 13 `WebGolden.*` entries and `Tools/web/golden_browsers.mjs`; the golden tests now render
  from `Tests/GoldenScenes`, which reproduces every golden exactly on studio
  (Metal), linux (Vulkan) and win-desktop (D3D12, max 1); the web's
  environment mips are box-filtered on the GPU (`CubeDownsampleShader`), so
  Chrome and Firefox match the Metal goldens to within one step in all 13
  (§11 Phase 5). Web ctest 77/77 on studio. Firefox 162 is now installed on
  studio (Homebrew cask). Safari is still to do, at studio's console.
  The Safari tabs those tries opened on studio are still open.
- FXC X3571 `pow` warnings in `PbrShader` on D3D12: fixed and merged.
- D3D12 override variants are precompiled (merged from `phase8-d3d12-variants`;
  eacp's `visitWithOverrides` is in develop through
  [eacp#519](https://github.com/eyalamirmusic/eacp/pull/519), §11 Phase 8).
  When a feature flag or asset changes, refresh `PrecompiledVariants.h` from
  the "no shader set lists its override values" lines a D3D12 run logs.
- Stale CPM caches deleted on studio, linux, win and the MacBook;
  `mbp-win-arm` and `orchestrator` weren't reachable and keep theirs, see §10.
- The studio leftover `~/Code/eacpblendersupport-materials` is deleted (no
  `materials` tmux session was left).

### Next steps (in order)
The materials polish, real transmission, the D3D12 override variants, the
transmission leftovers (lights in front of glass, instance scale in the
volume thickness) and the browser goldens for Chrome and Firefox are done
and merged into main (§11 Phase 5 and 8).

1. Browser goldens in Safari: run `golden_browsers.mjs --browser Safari` at
   studio's unlocked console.
2. Mobile support, iOS and Android (§13 Q2), once the machines for it are
   provided.

---

## 12. Risks

- **D3D12 on `win`**: render tests must run through `win-desktop`, whose availability
  depends on `owner` being logged in. WARP fallback is slow but correct.
- **Asahi Vulkan** (Honeykrisp) conformance or feature gaps (e.g. cube arrays, BC formats):
  query `Device::supports*` and degrade.
- **Blender exporter version drift** changes defaults (lighting units, WebP). Pin settings in
  `export_gltf.py` and record the Blender version in asset metadata.
- **Large assets** (Sponza, 4k textures): memory and load time. Measure in Phase 3 and add
  KTX2/BC later if needed.
- **Licensing**: keep the allow-list and attribution file honest. Never commit
  non-CC0/CC-BY models.

---

## 13. Open questions for you

1. **Loader:** OK with cgltf as a CPM-fetched C dependency (an exception to "JSON via Miro"),
   or do you prefer fastgltf, or a Miro-based own parser?
   *Decided (2026-12-16):* keep cgltf. It is already the loader, CPM-fetched in
   `CMake/ImportDependencies.cmake`.
2. **Platforms:** desktop three + web in scope? iOS/Android viewer wanted (eacp supports
   both; adds touch camera controls and a test lane)?
   *Decided (2026-12-16):* mobile is in scope, iOS and Android, alongside desktop and
   web. The machines (devices and hosts for running and testing) will be provided when
   that work starts. It needs touch camera controls (orbit, pinch zoom, two-finger
   pan), file opening through the platform picker or bundled samples, and a test lane
   per platform. Android: NDK/SDK on a build box, and runs on a real device over adb;
   the emulator translates Vulkan onto the host GPU, fine for smoke checks but not
   for goldens. iOS: Xcode on studio, with the Simulator for smoke checks.
   Per-device goldens are likely needed.
3. **Blender light units:** which exporter "Lighting Mode" (Standard/physical, Unitless,
   Raw) should the pipeline assume? This decides the intensity conversion.
   *Decided (Phase 3):* `Tools/blender/export_gltf.py` pins the exporter to Standard
   (`export_import_convert_lighting_mode="SPEC"`), and the renderer uses the glTF
   units as-is (lux for directional, candela for point and spot), as
   glTF-Sample-Viewer does; exposure brings scenes into range.
4. **Blender availability:** which boxes have Blender (version)? Needed for
   `rebuild_assets.py`, `.blend` opening and the live-link tests.
   *Answer (updated 2026-12-16):* Blender **5.3.1** (built 2026-12-08,
   glTF exporter "Khronos glTF Blender I/O v5.3.43") is installed on:
   - **MacBook**: `/Applications/Blender.app`.
   - **studio**: `/Applications/Blender.app`, a copy of the MacBook's (signature
     valid). `findBlender` and both scripts find it there.
   - **win**: `C:/Program Files/Blender Foundation/Blender 5.3/blender.exe`, from
     the official x64 MSI (SHA256 matched the published `blender-5.3.1.sha256`,
     Authenticode signed by Blender Foundation). `findBlender` looks there
     itself. The scripts look only at `BLENDER_SUPPORT_BLENDER`, PATH and
     `/Applications`, so the machine-level `BLENDER_SUPPORT_BLENDER` points at
     it. Both `ssh win` and `ssh win-desktop` see it.
   - **linux**: none yet. blender.org has no Linux arm64 build and Flathub has
     no aarch64 `org.blender.Blender`. Fedora's `blender` 5.3.0-3.fc45 is the
     only aarch64 option, and it needs 25 shared libraries and Python modules
     that are not installed, so it needs `sudo dnf install blender`. That is
     5.3.0, not 5.3.1.
   - **mbp-win-arm**: not installed. The VM was stopped. The official
     `blender-5.3.1-windows-arm64.msi` is the one to use.

   On studio and win-desktop, `BlenderLocator`, `BlendImport`, `RealBlender`
   (which really ran Blender, with no "skipped" line) and
   `Viewer.liveLinkBlender` passed. The live-link reload took 266 ms on
   average (worst 301 ms) on studio and 293 ms on average (worst 363 ms) on
   win. `rebuild_assets.py`, run into a temporary folder, wrote `LitRoom.glb`
   and `TwoBoneRig.glb` byte-identical to the committed assets on both
   machines.
5. **Render goldens:** per-backend goldens committed to the repo, or tolerance-only
   structural checks plus manual comparison?
   *Decided (Phase 3):* both. Structural checks stay, and `Golden/*` tests in
   `BlenderSupportRenderTests` render fixed scenes (the MaterialShowcase sphere grid
   with and without the studio environment, CheckerCube, MultiMaterial) at 160 to
   256 px with no MSAA, read back, and compare RGB against
   `Tests/Goldens/<metal|d3d12|vulkan>/<name>.png` (mean error ≤ 1, max ≤ 128,
   ≤ 0.5% of pixels over 24 steps). A failure writes actual, expected and diff
   PNGs to `<build>/Tests/GoldenOutput/<backend>/`. `BLENDER_SUPPORT_UPDATE_GOLDENS=1`
   rewrites the goldens instead; regenerate them on studio, linux and win-desktop
   and review the PNGs whenever the shading changes on purpose.
6. **Scope of PBR extensions:** which KHR_materials_* matter for your Blender content
   (transmission/glass, clearcoat, emissive strength)?
   *Decided (2026-12-16):* the implemented set (emissive_strength, unlit, ior,
   specular, clearcoat, transmission, volume) stays. Real transmission (glass
   shows the opaque scene behind it through a mip-filtered copy, as
   glTF-Sample-Viewer does) is done and merged into main (§11 Phase 8). Other
   extensions (sheen, iridescence, anisotropy, dispersion) only on demand.
7. **Library shape:** should the renderer be reusable by other eacp apps (PhysicsGame,
   LSEngine), i.e. a stable public API and maybe its own repo later, or is it demo-grade
   for now?
   *Decided (2026-12-16):* reusable by other eacp apps, kept in this repo. The public
   headers of `blender-support` and `blender-support-render` are an API that other
   eacp projects fetch through CPM. Split into its own repo only if that becomes
   painful.
8. **CI:** GitHub Actions from the start, or remote boxes only until Phase 3?
   *Decided (2026-12-16):* remote build boxes only (studio, linux, win/win-desktop),
   no GitHub Actions. GPU and golden tests need real GPUs.
