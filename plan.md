# EACPBlenderSupport: work plan

Goal: load models made in Blender into eacp apps, render them well (PBR, skinning,
animation, lights, environment lighting) on every eacp GPU backend (Metal, D3D12,
Vulkan, WebGPU), and ship a set of demo apps on top. Most of the work lives in this
repo. Anything that needs eacp itself is marked **⚠ EACP change (En)** inline and
collected in [EACP changes](#eacp-changes), with the reason it can't live here and
whether it can be prototyped here first.

eacp facts below were checked against `~/Code/eacp` at `develop` `a63b2410`
(2026-12-14). Paths starting `eacp/` are in that checkout.

---

## 1. What eacp already gives us for 3D

eacp has **no 3D scene or model layer** (no mesh/material/scene types, no glTF/OBJ
code, and no 3D roadmap in `Docs/` or the git log). Its **GPU layer, though, is
already a complete 3D-capable RHI**, so a renderer can be written downstream
without touching eacp for the core path.

### Exists (use as-is)

| Need | eacp support | Where |
| --- | --- | --- |
| Backends | Metal, D3D12, Vulkan (Linux/Android), WebGPU (web) behind one API | `eacp/Lib/eacp/GPU/README.md` §"The pieces", §"The web" |
| Shaders | C++ EDSL (`ShaderProgram`, `define()`, `Uniform<…>`, `EACP_SHADER`) emitting MSL/HLSL/GLSL/WGSL; hand-written `ShaderSource` also possible | `GPU/Codegen/ShaderProgram.h`, README §"A shader" |
| Build-time shader compile | `EACP_SHADER_SET()` + `eacp_add_precompiled_shaders` | `GPU/Codegen/ShaderSets.h`, `eacp/CMake/PrecompiledShaders.cmake` |
| Shader variants | `overrideConstant<T>` / `OverrideValues` (function constants / spec constants) | README §"Overrides" |
| Vertex/index buffers | `ShaderProgram::setVertices/setIndices` (u16/u32), or app-owned `Buffer`s via `RenderPass::bind(program, vertices)` + `drawIndexed` (what PhysicsGame does) | `GPU/Frame/RenderPass.h` (`bind`, `drawIndexed*`) |
| Vertex formats | Float1–4, packed `UNorm8x4`, `Float16x2/4`, `SNorm16x2/4` in the EDSL; every 8/16/32-bit int/norm in a hand-written `VertexLayout` | `GPU/Codegen/PackedVertex.h`, `GPU/Pipeline/VertexLayout.h` |
| Instancing | `instanceInput`, `setInstances`, `drawIndexedInstanced` | `ShaderProgram.h` header comment; `Apps/GPU/Instancing` |
| Indirect draws, occlusion queries | `drawIndirect`, `drawIndexedIndirect`, `OcclusionQueries` (none on web) | README §"Indirect draws", §"Occlusion queries" |
| Depth | `GPUView::setDepth`, `RenderPipelineDescriptor{depth, depthCompare, depthWrite, depthBias}`, reversed Z (`Mat4::perspectiveReversedZ`), D32F (fixed format) | README §"Pipeline state", §"Depth"; `GPU/View/GPUView.h` |
| Culling/winding | `CullMode`, `frontFace`; CCW front = **glTF's convention** | README §"Face culling" |
| Blending | presets + full `BlendState` | README §"Blending past the four named modes" |
| MSAA | `GPUView::setSampleCount`, multisampled render targets with resolve | README §"Multisampling a target" |
| Render to texture | `TextureDescriptor::renderTarget`, passes into level/slice/cube face, up to 8 MRTs (hand-written shader only) | README §"Rendering into a texture", §"Several targets at once" |
| Textures | 2D, cube, 2D array, cube array, 3D; uploaded or GPU-written; `makeTextureFromSubresources` | README §"Arrays, cube arrays and volumes" |
| Formats | RGBA8 (+sRGB), RGBA16F/32F, RG11B10F, RGB9E5, BC1–7 (+sRGB), 16-bit unorm, ints | README §"Texture formats" |
| Mipmaps | CPU chain (`mipmapped`, sRGB-correct) or `Frame::generateMipmaps` on GPU (not on web) | README §"Mipmaps" |
| Samplers | per-shader `TextureSampling`, or `Device::makeSampler(SamplerDescriptor)` with wrap/filter/aniso/compare | README §"Sampling", `GPU/SAMPLERS.md` |
| Shadow maps | sampleable depth, `sampleCompare` (PCF), depth arrays/cubes, `depthBias` | README §"Depth" |
| Storage buffers in vertex/fragment | `Uniform<InputBuffer>` / `StructInputBuffer<T>` readable in draws → **joint matrices, morph deltas, light lists** | README §"Buffers a shader stage reads"; `GPU/Codegen/ShaderMembers.h` |
| Compute | `ComputeProgram`, `ComputePass`, storage textures (writes cube faces as 2D array) → IBL prefiltering | README §"Compute", §"Storage textures" |
| Math | `Maths::Vec2/3/4`, column-major right-handed `Mat4` ([0,1] depth) with `lookAt`, `perspective`, `inverted`, `transposed`; GPU-layout-compatible | `eacp/Lib/eacp/Core/Maths/Vec.h`, `Mat4.h` |
| Input | `mouseDragged`, `mouseWheel` (+ scroll phase), magnify gesture, touch, `GameInput` gamepads | `Graphics/View/View.h` |
| File in | `View::filesDropped`, `chooseFileAsync(FilePickerOptions)` (macOS/Win/Linux), `MemoryMappedFile`, `FileWatcher` | `Graphics/View/View.h:295`, `Core/App/App.h:165-223`, `Core/Utils/` |
| Threads | `ThreadPool`, `TaskGroup`, `Async<T>`, `callAsync`; GPU objects are main-thread (owning thread) only | `Docs/Toolbox.md` §Threads, GPU README intro |
| Offscreen/readback | `View::renderToImage`, `Texture::read`, `OffscreenTarget` | `Graphics/View/View.h:197`, `GPU/Frame/Frame.h:163` |
| JSON | Miro reflection (`MIRO_REFLECT`, `fromJSON`) | `Docs/Toolbox.md` §Miro |
| UI | `UI::GPUComponent`, widget gallery (for inspector panels) | `Lib/eacp/UI/README.md` |
| Web | Emscripten + WebGPU, `eacp_add_app` builds a web executable too | `Docs/Web.md` |

### 3D demos/prior art to crib from

- `eacp/Apps/GPU/CubeMap/Main.cpp`: UV-sphere mesh, CPU `Mat4` camera, cube sampling, skybox, MSAA, `--check` headless verification through `Gallery::runOrCheck` (`Apps/Gallery/HeadlessCheck.h`).
- `eacp/Apps/GPU/Teapot`, `Maze`, `StencilShadows`, `DepthSampling`, `Instancing`.
- `~/Code/PhysicsGame/Lib/JoltEditor/Renderer/`: `OrbitCamera`/`ChaseCamera` (`Camera.h`), lit EDSL shader with model + normal matrices (`LitShader.h`), the multi-mesh draw loop `pass.bind(program, mesh.vertices); pass.drawIndexed(...)` (`SceneRenderer.cpp:570`), instanced forests.
- `~/Code/LSEngine/Lib/LSEngine/Editor3D/`: 3D editor viewport, gizmo, bounds tree.
- `~/Code/dhewm3/neo/renderer/RenderBackend_Eacp.cpp`, `~/Code/QuakeEACP/code/renderergl2/eacp/tr_rhi_eacp.cpp`: full game renderers on eacp, the stress-test reference for hand-written shaders.
- None of them loads a model file: there is **no glTF/OBJ prior art** in `~/Code`.

### Gaps that matter here

| Gap | Effect on this project | Handling |
| --- | --- | --- |
| No quaternion type, no TRS compose/decompose (`Core/Maths/` is Vec + Mat4 only) | glTF node rotations, animation slerp | Downstream `BlenderSupport/Maths` first. ⚠ EACP change (E1), optional |
| **Codegen texture slots capped at 8 per program** (`GPU/Codegen/ShaderBindings.h:11`), and D3D12 has 8 (`t0–t7`, buffers from `t8`; README §"Textures in the vertex stage") | Full PBR (5 material maps) + IBL (irradiance, prefiltered specular, BRDF LUT) = 8, so a shadow map is the 9th | Pack and use SH irradiance to stay ≤ 8 (see §5). ⚠ EACP change (E2) once shadows land |
| `Graphics::Image` decodes PNG/JPEG to **8-bit RGBA only**, through **platform codecs**: ImageIO on Apple with a DeviceRGB, premultiplied slow path (`Graphics/Image/Image-Apple.mm`), WIC on Windows, stb on Linux and web | Data textures (normal, metallic-roughness) may be colour-converted or alpha-quantised differently per OS. No 16-bit PNG, no `.hdr`/EXR for environments, no WebP. Lives in `eacp-graphics` (needs `EACP_HAS_DRAW`), so the GPU-free loader can't use it | Decode with our own stb_image (`STB_IMAGE_STATIC`, see §4). ⚠ EACP change (E3), optional |
| EDSL vertex inputs are float-only (`ShaderProgram.h` `toVertexFormat`: "matrix/integer/bool are never attributes") | glTF `JOINTS_0` is u8/u16 | Widen to float, or `UNorm8x4 × 255`, at load. ⚠ EACP change (E4), nice-to-have |
| No GLSL-style `inverse` in the EDSL (README §"What the EDSL has") | Normal matrix | Compute on CPU (`Mat4::inverted().transposed()`) per node. No change |
| Drawable is `BGRA8Unorm`, not sRGB (`GPU/View/GPUView-Apple.mm:94`, `Frame.h:443`) | Linear lighting needs an explicit encode | Render to `RGBA16Float`, then tonemap + sRGB encode in a final pass. No change |
| EDSL emits one fragment output (README §"Several targets at once") | Deferred / OIT need hand-written shaders | Forward renderer, so not needed. ⚠ E5, low |
| Web: no GPU mip generation, no file picker (roadmap, `Docs/Web.md` "Not there yet"), no `filesDropped` on the web surface, threads only in `THREADS` apps | Web demo | Embed assets (ResEmbed), CPU mips, prefilter IBL offline or in compute. ⚠ E6 (web file picker) is eacp roadmap, not ours |
| Test helpers (`eacp/Tests/Pixels.h`, `Tests/GPU/Common.h` readback) aren't exported | Golden-image tests | Write a small equivalent here. ⚠ E7, low |
| No HDR display output, depth format fixed at D32F(S8) | None for this scope | None |

---

## 2. Principles and repo layout

- **CPU side is GPU-free and unit-testable everywhere.** Parsing, the scene model,
  animation sampling and skinning palettes link `eacp-core` only, as the scaffold's
  `blender-support` target does, so tests run on Linux/web lanes without a device.
- **The GPU side is a separate target** that turns a `Model` into GPU resources and draws it.
- Follow eacp style: C++20, Allman, 85 columns, RAII, `Vector`/`Array` from
  ea_data_structures, `std::function` members with no-op defaults, `Strings::format`,
  `Thread`/`ThreadPool` and never raw `std::thread`, no `<mutex>` in public headers.
- One responsibility per file. Names over comments.

```
Lib/BlenderSupport/          blender-support          (eacp-core; + cgltf, stb_image, mikktspace PRIVATE)
  Model/      Model.h, Mesh.h, Material.h, Node.h, Skin.h, Animation.h, Light.h, Camera.h
  Import/     GltfImporter.{h,cpp}, ObjImporter (later), ImageDecode.{h,cpp}, Tangents.cpp
  Maths/      Quat.h, Transform.h (TRS), Bounds.h        (upstream candidates, E1)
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

**What the scaffold actually has** (builds and passes tests on studio, linux, win):

- `CMake/Findeacp.cmake`: `CPMAddPackage(NAME eacp GITHUB_REPOSITORY eyalamirmusic/eacp
  GIT_TAG develop EXCLUDE_FROM_ALL YES OPTIONS "EACP_BUILD_WEBVIEW OFF")`. The CPM name is
  `eacp`, so the local override is `-DCPM_eacp_SOURCE=…` (case-sensitive). `GIT_TAG develop`
  floats. Pin it to a commit once Phase 1 starts so builds are reproducible.
- Top-level `CMakeLists.txt` sets `CMAKE_CXX_SCAN_FOR_MODULES OFF` before
  `find_package(eacp)` (E8), then runs `eacp_default_setup()` when top-level, and gates
  `Apps/` on `EACP_HAS_GPU`. Options: `BLENDER_SUPPORT_ENABLE_EXAMPLES`, `BLENDER_SUPPORT_ENABLE_TESTS`.
- `Lib/BlenderSupport/`: target **`blender-support`** (static, links `eacp-core`),
  namespace **`BlenderSupport`**, include root `Lib/` (`<BlenderSupport/BlenderSupport.h>`).
  Holds `ModelFormat.{h,cpp}` (`formatFromPath` → GLTF/GLB/Unknown) and the umbrella header.
- `Apps/Viewer/`: `eacp_add_app(Viewer …)`, links `blender-support` + `eacp-gpu`.
- `Tests/`: NanoTest executable **`BlenderSupportTests`** (`nano_add_executable`),
  currently `ModelFormatTests.cpp`.

The tree above is the target layout. Subfolders of `Lib/BlenderSupport/` and the
`blender-support-render` target (`Lib/BlenderSupportRender/`, namespace
`BlenderSupport::Render`) are added as phases need them. New test files go into
`BlenderSupportTests`, plus a separate `BlenderSupportRenderTests` for device tests.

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
non-static stb implementations into `eacp-graphics` on Linux and the web
(`Graphics/Image/Image-Linux.cpp`, `Graphics/CMakeLists.txt`) and a second
non-static copy would clash at link time. This gives byte-identical decoding on all
platforms, 16-bit PNG, and `.hdr` (`stbi_loadf`) for environments. EXR (tinyexr)
comes later if wanted. Colour textures go to `RGBA8UnormSrgb`, data textures to `RGBA8Unorm`.
(⚠ E3 is the upstream alternative.)

Mip chains: eacp's CPU `mipmapped` path (identical on all backends, sRGB-correct),
uploaded on the main thread. Decoding runs on `ThreadPool::shared()`.

---

## 4. Scene/data model (CPU, `blender-support`)

Plain value types, no GPU handles, built to be compared in tests:

- `Model`: `Vector<Mesh>`, `Vector<Material>`, `Vector<TextureRef>`/`Vector<ImageData>`,
  `Vector<Sampler>`, `Vector<Node>`, `Vector<Scene>` (+ default scene), `Vector<Skin>`,
  `Vector<Animation>`, `Vector<Camera>`, `Vector<Light>`, `Bounds`, `Vector<std::string> warnings`.
- `Mesh` → `Vector<Primitive>`: one interleaved `Vertex` stream (position, normal,
  tangent (xyz + sign), uv0, uv1, colour, joints (as float4), weights), `Vector<uint32_t>`
  indices (u16 when the count allows), `materialIndex`, `MorphTarget`s (position, normal
  and tangent deltas), local `Bounds`. Topology: triangles, with strips/fans converted. Lines and
  points are kept for debug drawing.
- `Material`: glTF metallic-roughness (base colour factor + texture, metallic/roughness
  factors + texture, normal + scale, occlusion + strength, emissive + factor + strength),
  `alphaMode` (Opaque/Mask/Blend) + cutoff, `doubleSided`, `unlit`, `TextureTransform`
  per slot, texcoord set per slot. Later: clearcoat, transmission, ior, specular, sheen.
- `Node`: name, parent/children, local TRS (or matrix, decomposed), mesh/skin/camera/light,
  morph weights.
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

**Forward PBR, HDR, linear.** Per frame: (shadow pass) → opaque + masked (front to
back) → sky → blended (back to front, `depthWrite = false`) → tonemap pass into the
`BGRA8Unorm` drawable with sRGB encode in the shader (ACES-fit or Khronos PBR Neutral,
plus exposure).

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
- **Texture slot budget (8, see E2):** baseColor, metallicRoughness (with occlusion
  packed in when the file shares an ORM texture; otherwise occlusion is its own slot),
  normal, emissive, occlusion = up to 5. IBL: **irradiance as 9 SH coefficients in
  uniforms** (0 slots), prefiltered specular cube, BRDF LUT = 2. Total 7, leaving 1 for
  a shadow map (cascades as one `Texture2DArray` depth). Point-light cube shadows or
  more maps need **E2**.
- **IBL:** load `.hdr` equirect → `RGBA16Float` cube via a render-to-cube-face pass or
  compute (`setOutputTextureAsArray`), prefilter specular per mip level by GGX importance
  sampling (`ColorTarget::level`), project SH on CPU from a small cube readback or
  directly from the equirect, BRDF LUT computed once (or baked as an `RG16Float` asset).
  On the web (no GPU mip generation, no blocking readback outside the nested pump) use CPU
  SH and the same GPU prefilter passes, which need neither.
- **Lights:** KHR_lights_punctual in a `StructInputBuffer<LightRecord>` (count in
  uniforms), Blender-exported intensities converted per the exporter's lighting-mode
  setting (see open questions). A default 3-point rig + environment when the file has none.
- **Skinning:** joint matrices in a per-frame `StructInputBuffer<Float4x4>`/`InputBuffer`
  (`read4` ×4) updated through eacp's streaming buffers (README §"Writing a buffer the GPU
  may be reading"). Vertex shader blends 4 influences. Joints arrive as float4 (E4 avoids it).
- **Morph targets:** deltas in an `InputBuffer` indexed by `vertexId()` × target count, weights
  in uniforms (cap 8 active). GPU skinning first. Compute pre-skinning later if
  profiling asks for it.
- **Alpha:** Mask = `discard` below cutoff. Blend = sorted per primitive by view depth.
  No OIT.
- **Shadows (later):** directional light cascaded shadow maps into a depth `TwoDArray`,
  `depthBias`, `sampleCompare` PCF (all present in eacp, README §"Depth").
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
  tangents on, Draco off, images PNG/JPEG not WebP, lighting mode chosen per §11 Q4,
  animations as actions/NLA tracks, shape keys on, selected-only optional). Run as
  `blender -b in.blend --python export_gltf.py -- out.glb`.
- `rebuild_assets.py`: re-exports every `Assets/src/*.blend` → `Assets/*.glb`, so test
  assets are reproducible and reviewable. Run on studio (macOS, where Blender is likeliest
  installed. Confirm, see §11).
- `eacp_live_link` add-on (Phase 7): a panel button / on-save handler that exports to a
  watched folder. The Viewer's eacp `FileWatcher` reloads the model and keeps the camera.
  No socket protocol needed. An HTTP push through eacp `Network` is a possible later step.
- Python is tested by running the export on sample `.blend`s in CI-like scripts on studio
  and loading the result with the C++ loader tests.

---

## 7. Demos (`Apps/`)

Each is an `eacp_add_app` target (as the scaffold's `Viewer`), with a `--check`
headless mode in the style of `eacp/Apps/Gallery/HeadlessCheck.h`, which renders known
frames and prints/compares measurements so the demos double as integration tests.

1. **Viewer**: open via file picker (`chooseFileAsync`), drag and drop (`filesDropped`) or
   command line. Orbit camera, frame-to-fit, scene/node tree, toggle wireframe/normals/
   bounds, environment picker, exposure, MSAA. Grows across phases.
2. **MaterialShowcase**: grid of spheres sweeping metallic × roughness plus the Khronos
   material test models, side-by-side environment switch. Validates the BRDF.
3. **AnimatedCharacter**: skinned + morphing character (Khronos `Fox`, `CesiumMan`,
   `RiggedFigure`, a Blender-made rig), clip list, play/pause/scrub/speed, crossfade
   between two clips, skeleton overlay.
4. **LitScene**: Blender-built room with KHR punctual lights (point/spot/directional),
   emissive, shadows (Phase 6), glTF camera fly-through.
5. **LiveLink**: Viewer + file watcher + the Blender add-on. Edit in Blender, see it in eacp.
6. **Web build**: Viewer and MaterialShowcase as `eacp_add_app` web executables with
   embedded assets (ResEmbed), since there's no web file picker or file drop yet (E6).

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
  string). Tangent generation vs reference. Quaternion/TRS maths. Animation sampling
  (step/linear/cubic) against hand values. Skin palette. Morph blending. Bounds. Light/camera import.
- **Sample-asset conformance:** load every allow-listed Khronos model and assert no
  errors and sane bounds, plus a few spot values per model.
- **Render tests (need a device, self-skip without one, as eacp's GPU tests do):** render
  fixed camera/scene into an offscreen `RGBA8` target (`renderTarget` texture or
  `View::renderToImage`), read back, compare to golden PNGs **per backend family** with a
  tolerance (mean/max channel error and % pixels over threshold), and write a diff image on
  failure. Start with structural checks that need no goldens (centre pixel is lit,
  background where expected, the mirrored node isn't culled, the alpha-mask hole is
  transparent), then add goldens once output stabilises. A small helper equivalent to
  `eacp/Tests/Pixels.h` lives here (E7).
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
| Web / WebGPU | `linux` or `studio` with emsdk (confirm) | node unit tests + headless Chrome render smoke |

- Code reaches boxes by `git push <host>:<path> HEAD:refs/heads/wip`. Check the box's
  `git status` first.
- Configure: `cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DEACP_UNITY_BUILD=OFF`,
  warnings as errors in CI like eacp (`CMAKE_COMPILE_WARNING_AS_ERROR=ON`,
  `EACP_SHADER_WARNINGS_AS_ERRORS=1`).
- GitHub Actions later, mirroring eacp's `build.yml` lanes (macOS, Windows MSVC, Linux
  clang with lavapipe + headless Weston, web). Cache CPM sources.
- **When an EACP change is needed:** stage a workspace with the `workspace` skill
  (sibling checkouts `eacp/` + `EACPBlenderSupport/` under one folder, master
  CMakeLists with `CPM_eacp_SOURCE` pointing at the sibling), configure **from the
  workspace root only**, commit inside each checkout, land the eacp PR first, then bump
  the pinned eacp commit (`GIT_TAG`) in `CMake/Findeacp.cmake`.
- Tests: `ctest` runs `BlenderSupportTests` (NanoTest, grouped by prefix).

---

## 11. Milestones

Ordered so Phases 0 to 5 need **no eacp changes**.

### Phase 0: scaffold and build
- [x] CMake + CPM eacp (`GIT_TAG develop`), `blender-support` lib, `Viewer` app, `BlenderSupportTests` (NanoTest)
- [x] Builds and tests green on studio, linux, win
- [ ] Pin eacp to a commit instead of `develop`
- [ ] Fetch cgltf, stb (static), mikktspace via CPM. Dependency notes in README
- **Accept:** clean configure+build+ctest on all three boxes. `-DCPM_eacp_SOURCE` works.

### Phase 1: CPU glTF loader
- [ ] `Model` types, `GltfImporter` (glb/gltf/data URIs/external files), accessor unpack, sparse
- [ ] Normal/tangent generation, bounds, error reporting, unsupported-extension reporting
- [ ] `ImageDecode` (stb, sRGB vs data flags), parallel decode with main-loop fallback
- [ ] `Quat`, `Transform`, `Bounds` maths + tests
- [ ] Own asset set v1 + `export_gltf.py`, Khronos allow-list fetch
- **Accept:** all unit tests pass on 3 desktop lanes + web/node. Every allow-listed
  Khronos static model loads with zero errors. Fuzz-ish malformed corpus never crashes.

### Phase 2: first pixels, static viewer
- [ ] `GpuModel` upload (buffers, sRGB/linear textures + mips, samplers from glTF)
- [ ] Unlit → simple lit shader, depth, MSAA, back-face culling + mirrored nodes, double-sided
- [ ] `OrbitCamera`, frame-to-fit, open via picker / drag-drop / argv
- [ ] Viewer `--check` + structural render tests
- **Accept:** DamagedHelmet, Duck, own multi-material + mirrored assets render correctly
  on Metal, D3D12 (win-desktop), Vulkan. Render tests pass.

### Phase 3: PBR + IBL + tonemapping
- [ ] HDR target + tonemap/sRGB pass, exposure
- [ ] Metallic-roughness BRDF, normal/occlusion/emissive maps, texture transform, uv1
- [ ] Alpha mask/blend with sorting
- [ ] Environment: `.hdr` → cube, SH irradiance, prefiltered specular, BRDF LUT, sky
- [ ] Punctual lights from file + default rig
- [ ] MaterialShowcase demo, first golden images
- **Accept:** MetalRoughSpheres, NormalTangentMirrorTest, AlphaBlendModeTest,
  TextureTransformTest match glTF-Sample-Viewer visually. Slot budget ≤ 8.

### Phase 4: animation
- [ ] `AnimationPlayer` (T/R/S, step/linear/cubic), node hierarchy update
- [ ] GPU skinning via storage buffer, morph targets
- [ ] AnimatedCharacter demo (clip list, scrub, crossfade, skeleton overlay)
- **Accept:** SimpleSkin, RiggedSimple, CesiumMan, Fox, AnimatedMorphCube,
  MorphStressTest animate correctly. A Blender-made rig round-trips. Sampling tests exact.

### Phase 5: web
- [ ] Viewer + MaterialShowcase as web executables with embedded assets
- [ ] CPU paths for mips/SH, no blocking readback in render
- **Accept:** runs in Chrome with WebGPU. Node unit tests green.

### Phase 6: shadows and the LitScene (may need E2)
- [ ] Directional CSM (depth array + `sampleCompare` PCF + `depthBias`), spot shadows
- [ ] LitScene demo with Blender-authored lights and camera
- **Accept:** stable, acne-free shadows on all backends within the 8-slot budget, or
  E2 landed for point-light cube shadows.

### Phase 7: Blender workflow
- [ ] `eacp_live_link` add-on + Viewer hot reload via `FileWatcher`
- [ ] Open `.blend` through a headless Blender subprocess (`Processes`) when available
- [ ] OBJ import (optional)
- **Accept:** save in Blender, Viewer updates in < 2 s with camera preserved.

### Phase 8: extensions and polish (pick by need)
- [ ] KHR_materials_emissive_strength / clearcoat / transmission / ior / specular / unlit
- [ ] KHR_mesh_quantization, EXT_meshopt_compression. Draco / WebP / KTX2 by demand
- [ ] Precompiled shader sets. Instanced draws for repeated meshes (EXT_mesh_gpu_instancing)
- [ ] Upstream E1/E3/E4/E7 if they proved themselves here

---

## 12. EACP changes

None block Phases 0 to 5. Each starts downstream where it can.

| ID | Change | Why it can't (only) live here | Prototype here first? | Priority |
| --- | --- | --- | --- | --- |
| **E1** | `Maths::Quat` (from axis-angle/euler/matrix, `*`, `slerp`, `normalize`, `toMat4`) and `Mat4::fromTRS(t, r, s)` + `decompose` in `Core/Maths/` | It **can** live here. Upstream only because every 3D eacp app (PhysicsGame, LSEngine) needs it and `Maths` types are registered as shader values (`GPU/Codegen/MathValues.h`) | **Yes**: write `BlenderSupport/Maths/Quat.h` in eacp style (plain struct, `x y z w`, `EACP_SHADER_VALUE`-compatible), upstream unchanged later | Low, after Phase 4 |
| **E2** | Raise the codegen/program texture-slot limit from 8 to 16: `maxTextureSlots` in `GPU/Codegen/ShaderBindings.h`, and on D3D12 move the buffer SRV base off `t8` (`RenderPass::samplerRegisterBase`, root signature) so 16 texture SRVs fit; Metal/Vulkan already allow 16 (`RenderPass::maxStageTextureSlots`) | Binding layout and root signature are backend internals; no downstream shader can exceed the device's slot table | **No** (only the packing workarounds: ORM packing, SH irradiance, array textures for cascades) | Medium, needed for full PBR + IBL + >1 shadow map, i.e. Phase 6+ |
| **E3** | `Graphics::Image` decode options: a "data" mode with no colour management and no premultiply round trip (Apple slow path in `Image-Apple.mm` goes through a DeviceRGB premultiplied `CGBitmapContext`), 16-bit and float (HDR) outputs, optionally one stb codec on every platform for consistency; possibly moving the codec out of `eacp-graphics` so GPU-free code can decode | Platform codec behaviour is inside eacp | **Yes**: this repo's static stb `ImageDecode` is the prototype. Upstream if other projects want it | Low |
| **E4** | Integer vertex inputs in the EDSL (`vertexInput` of `uint8_t[4]`/`uint16_t[4]` → `UInt4`), extending `toVertexFormat`/`VertexFormatOf` in `GPU/Codegen/ShaderProgram.h` and the emitters | EDSL type system is eacp's | Workaround only (joints as float4 or `UNorm8x4 × 255`) | Low |
| **E5** | Multiple fragment outputs in the EDSL | Emitter feature | No. Only needed for deferred/OIT, which isn't planned | Very low |
| **E6** | Web file picker (`<input type=file>`) and `filesDropped` on the web surface | Platform layer. Already on eacp's web roadmap (`Docs/Web.md` "Not there yet") | No. Embed assets meanwhile | Low (ask eacp roadmap) |
| **E7** | Export test support (`Tests/Pixels.h` tolerant compares, GPU readback helpers) as an installable `eacp-test-support` target | Lives in eacp's `Tests/`, not a library | **Yes**: small local helper, upstream if it converges | Low |

### Consumer ergonomics (found while scaffolding, all low priority, workaround in place)

| ID | Gap | Downstream workaround (already in place) | Possible eacp fix |
| --- | --- | --- | --- |
| **E8** | `eacp_default_setup()` exists only after eacp is added, so it can't turn off `CMAKE_CXX_SCAN_FOR_MODULES` for eacp's own targets. On Linux that meant ~400 module-scan steps | `set(CMAKE_CXX_SCAN_FOR_MODULES OFF)` before `find_package(eacp)` in the top-level `CMakeLists.txt` | eacp sets it in its own top-level `CMakeLists.txt` (or on its targets) when it isn't the top-level project |
| **E9** | Same ordering problem for the macOS deployment target that `eacp_default_setup()` sets: on a first configure, eacp's targets are created before it is set. Fragile, though no warnings yet | None needed yet. Pass `-DCMAKE_OSX_DEPLOYMENT_TARGET` explicitly if it ever bites | eacp applies its Apple floor (`CMake/AppleSetup.cmake`) as soon as it is added, before defining targets |
| **E10** | `EACP_BUILD_WEBVIEW OFF` doesn't stop the WebKitGTK engine/helper targets (`eacp-webkit-engine-gtk`, the WebView protocol/bridge targets) being defined on Linux when WebKitGTK is installed. They sit outside the `EACP_HAS_WEBVIEW` gate in `eacp/Lib/eacp/WebView/CMakeLists.txt` | `EXCLUDE_FROM_ALL YES` on the `CPMAddPackage`, so they're never built | Move those targets inside the `EACP_HAS_WEBVIEW` gate |
| **E11** | No documented "use eacp as a dependency" guide or template. Downstream projects disagree on the CPM package name: ClayEACP uses `NAME EACP` (→ `CPM_EACP_SOURCE`); ShaderToyEACP, Mario-EACP and QuakeEACP use `eacp` | This repo uses `NAME eacp` (→ `CPM_eacp_SOURCE`), matching the majority | A `Docs/Consuming.md` (or README section) with a canonical `Findeacp.cmake`, the package name, `EXCLUDE_FROM_ALL`, recommended options, and an `eacp_add_app` + NanoTest template |
| **E12** | eacp's examples are Gallery demos (`EACP_DEMO`, `eacp_add_demo`), so a downstream app copying one has to rewrite it with its own `main()` and `eacp_add_app` | Apps here are written directly as `eacp_add_app` targets with their own entry point | Document the mapping from demo to standalone app, or let `eacp_add_demo`-style sources also build standalone outside eacp |
| **E13** | macOS prints "This app has no icon…" for every app without an icon (cosmetic) | Ignored. Optionally `eacp_set_app_icon(<app> IMAGE …)` later | Make the notice opt-in, or once per configure rather than per app |

Inline markers in the text: ⚠ EACP change (E1) quaternions · (E2) texture slots ·
(E3) image decode · (E4) integer vertex inputs · (E5) MRT · (E6) web file input · (E7) test helpers · (E8–E13) consumer ergonomics.

---

## 13. Risks

- **8-slot budget** (E2) may force compromises before shadows. Mitigated by packing and SH.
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

## 14. Open questions for you

1. **Loader:** OK with cgltf as a CPM-fetched C dependency (an exception to "JSON via Miro"),
   or do you prefer fastgltf, or a Miro-based own parser?
2. **Image decode:** own static stb in this repo (recommended), or push E3 into eacp now?
3. **Platforms:** desktop three + web in scope? iOS/Android viewer wanted (eacp supports
   both; adds touch camera controls and a test lane)?
4. **Blender light units:** which exporter "Lighting Mode" (Standard/physical, Unitless,
   Raw) should the pipeline assume? This decides the intensity conversion.
5. **Blender availability:** which boxes have Blender (version)? Needed for
   `rebuild_assets.py`, `.blend` opening and the live-link tests.
6. **Render goldens:** per-backend goldens committed to the repo, or tolerance-only
   structural checks plus manual comparison?
7. **Scope of PBR extensions:** which KHR_materials_* matter for your Blender content
   (transmission/glass, clearcoat, emissive strength)?
8. **E2 timing:** OK to plan an eacp PR raising texture slots to 16 before Phase 6, or
   keep within 8 and limit shadows to one directional CSM?
9. **Library shape:** should the renderer be reusable by other eacp apps (PhysicsGame,
   LSEngine), i.e. a stable public API and maybe its own repo later, or is it demo-grade
   for now?
10. **CI:** GitHub Actions from the start, or remote boxes only until Phase 3?
