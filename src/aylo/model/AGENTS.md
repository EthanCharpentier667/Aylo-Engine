# model — the 3D model files

Reads glTF (`.gltf`, `.glb`), FBX and OBJ files into plain data (`Model`: vertices, indices, parts, images), with no
GPU and no ECS. Shared library `model` (`aylo-model`, in `lib/`), namespace `aylo::model`, the readers in `detail/`
(`aylo::model::detail`).

## Boundaries

- Depends on `core` and `contract-renderer` (the `StaticMeshDesc` it reads into), and privately on cgltf, ufbx and
  mikktspace: the only module that links them (rule 7 of the root `AGENTS.md`).
- Knows no ECS and no plugin. The mesh plugin uploads what it reads; the animation plugin reads skeletons and clips
  (`Skeleton.hpp`, `Clip.hpp`, `loadAnimations`) from it on both sides (`docs/animation/design.md`, decision A4).
- Not a plugin library: it has no entry point and lives in `lib/`.

## Invariants

- A file that cannot be read throws `core::asset::exceptions::AssetLoadException` naming the file and why; bytes from a
  file never crash.
- A model is in metres, Y up, whatever its format says (FBX units and axes are converted).

## Tests and docs

- Tests: `tests/plugins/` (`ModelLoaderTests`, `TangentsTests`, the `GltfLoader` tests of `MeshTests`, and
  `SkeletonTests` on the skinned models of `data/`, made by `data/make_skinned.py` in Blender), next to the helpers
  that write test models.
- Docs: `docs/Modules.md`, `docs/3d/design.md`, `docs/animation/design.md`.
