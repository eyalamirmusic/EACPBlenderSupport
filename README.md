# EACPBlenderSupport

Models made in [Blender](https://www.blender.org), rendered with
[eacp](https://github.com/eyalamirmusic/eacp).

Load glTF 2.0 scenes from Blender into CPU memory without a GPU. The importer
reads meshes, PBR materials, textures, nodes, cameras, punctual lights, skin
bindings and morph targets. Animation clips and rendering are planned. The
`Viewer` demo still draws a triangle.

```cpp
#include <BlenderSupport/BlenderSupport.h>

auto result = BlenderSupport::importGltf("Scene.glb");
```

On success, `result.model` contains the scene and any warnings. On failure,
`result.error` describes the problem. The overload taking a byte span accepts
an optional directory for external resources. Relative URIs must resolve
within that directory (the working directory by default) or within the file's
parent directory for path-based imports. Embedded data URIs also work.

## Building

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug -DEACP_UNITY_BUILD=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

CPM fetches eacp from the `develop` branch. Pass
`-DCPM_eacp_SOURCE=$HOME/Code/eacp` to build against a local checkout instead.

Tests fetch the Khronos Box and Avocado GLBs by default. CMake verifies their
hashes and writes the credits and licenses to `build/Tests/Assets/ATTRIBUTION.md`.
Pass `-DBLENDER_SUPPORT_FETCH_SAMPLE_ASSETS=OFF` to skip these downloads and tests.

## Import dependencies

CPM fetches pinned revisions from `CMake/ImportDependencies.cmake`. These are
private to `blender-support`.

- [cgltf](https://github.com/jkuhlmann/cgltf) (MIT) parses glTF and GLB.
- [stb_image](https://github.com/nothings/stb) (public domain or MIT) provides
  PNG, JPEG and Radiance HDR decoding. Its functions have internal linkage so
  the loader can coexist with eacp's image codec on Linux and the web.
- [MikkTSpace](https://github.com/mmikk/MikkTSpace) (zlib) generates tangent
  frames for normal mapping.
- [meshoptimizer](https://github.com/zeux/meshoptimizer) v1.3 (MIT) decodes
  `EXT_meshopt_compression` and `KHR_meshopt_compression` buffer views. Only
  its three decoder sources are compiled, into the static library.

For local sources, set `CPM_cgltf_SOURCE`, `CPM_stb_SOURCE`,
`CPM_mikktspace_SOURCE` or `CPM_meshoptimizer_SOURCE` to the corresponding
checkout path at configure time.
