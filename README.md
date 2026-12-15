# EACPBlenderSupport

Models made in [Blender](https://www.blender.org), rendered with
[eacp](https://github.com/eyalamirmusic/eacp).

Blender exports a scene as glTF 2.0 (`.gltf` with its buffers, or a single
binary `.glb`). This library is where loading those files into meshes,
materials and textures eacp's GPU module can draw will live, along with demo
apps that show them.

It is a scaffold for now: the library only tells a glTF file from a GLB one,
and the `Viewer` demo draws a triangle in an eacp `GPUView`.

```cpp
#include <BlenderSupport/BlenderSupport.h>

auto format = BlenderSupport::formatFromPath("Scene.glb");
```

## Building

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

eacp's `develop` branch is fetched through CPM; pass
`-DCPM_eacp_SOURCE=$HOME/Code/eacp` to build against a local checkout instead.
