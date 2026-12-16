# EACPBlenderSupport

Models made in [Blender](https://www.blender.org), rendered with
[eacp](https://github.com/eyalamirmusic/eacp).

Blender exports a scene as glTF 2.0 (`.gltf` with its buffers, or a single
binary `.glb`). This library is where loading those files into meshes,
materials and textures eacp's GPU module can draw will live, along with demo
apps that show them.

The library provides CPU scene types, bounds maths and file format detection.
The `Viewer` demo draws a triangle in an eacp `GPUView`.

```cpp
#include <BlenderSupport/BlenderSupport.h>

auto format = BlenderSupport::formatFromPath("Scene.glb");
```

## Building

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug -DEACP_UNITY_BUILD=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

CPM fetches eacp from the `develop` branch. Pass
`-DCPM_eacp_SOURCE=$HOME/Code/eacp` to build against a local checkout instead.

## Import dependencies

CPM fetches pinned revisions from `CMake/ImportDependencies.cmake`. These are
private to `blender-support`.

- [cgltf](https://github.com/jkuhlmann/cgltf) (MIT) parses glTF and GLB.
- [stb_image](https://github.com/nothings/stb) (public domain or MIT) provides
  PNG, JPEG and Radiance HDR decoding. Its functions have internal linkage so
  the loader can coexist with eacp's image codec on Linux and the web.
- [MikkTSpace](https://github.com/mmikk/MikkTSpace) (zlib) generates tangent
  frames for normal mapping.

For local sources, set `CPM_cgltf_SOURCE`, `CPM_stb_SOURCE` or
`CPM_mikktspace_SOURCE` to the corresponding checkout path at configure time.
