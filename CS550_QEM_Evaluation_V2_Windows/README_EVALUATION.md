# CS 550 — QEM simplification evaluation update

This is a complete replacement set of the original Project 1 source files plus the new evaluation tools. Changes are limited to `src/main.cpp`, `src/mesh.cpp`, and `tools/evaluate_meshes.py`; the other C/C++ files retain the uploaded originals.

## Windows build

Keep your existing `glm/` and `glfw-3.5.1/` directories in the Project_implementation folder; the GLFW ZIP is also supplied separately with the original coursework and may be extracted as `glfw-3.5.1/`. Copy the files from this update to your Project_implementation directory, preserving `src/`, `models/`, and `tools/`. Keep the supplied `CMakeLists.txt`.

On x64 Native Tools Command Prompt or Developer Command Prompt:

```cmd
cmake -S . -B build-windows -A x64
cmake --build build-windows --config Release
build-windows\Release\learnply2.exe models\bunny.ply
```

If you use `build` instead of `build-windows`, remove its old cache first. The update is designed for the standard OpenGL fixed-function context provided by GLFW.

## Controls

- Left drag: rotate model; `1` wireframe; `2` silhouette; `S` 10% of remaining triangle reduction; `R` camera reset; `O` reload original mesh; `Esc` exit.
- `E`: evaluate 0%, 25%, 50%, 75%, and 90% triangle reduction independently relative to the **original loaded mesh**. The viewer is restored to its prior mesh after the tests.

The key `E` outputs in `results/` (example for Bunny):

- `bunny_qem_runtime.csv`: requested/achieved triangle counts, vertex/edge counts, actual reduction percentages, and QEM-only elapsed wall-clock time.
- `bunny_reduction_{0,25,50,75,90}.ply`: exported simplified triangle meshes.
- `bunny_reduction_{level}_wireframe.bmp` and `_silhouette.bmp`: actual OpenGL framebuffer screenshots with the same camera view and drawing mode.

The command executes independent mesh simplifications; it excludes PLY load/mesh export/screenshot time from the timer. Results depend on processor, compiler, model, and current camera orientation (only for screenshots). Exports use the actual loaded model name (e.g., `bunny_reduction_25.ply` or `happy_reduction_25.ply`).

## Quantitative evaluation and comparison panels

```cmd
python -m pip install numpy scipy trimesh matplotlib pillow
python tools\evaluate_meshes.py --model bunny
```

The script creates (run `--model happy` after evaluating Happy Buddha):

### Python evaluation (Anaconda Prompt)

Activate your existing environment, navigate to this **same** project directory, then execute:

```cmd
conda activate lidar
python tools\evaluate_meshes.py --model happy
```

Default: **30,000 samples per surface, five independent sampling repetitions, seed 550**. To change this:

```cmd
python tools\evaluate_meshes.py --model happy --samples 50000 --repeats 10 --seed 550
```

- `results/qem_evaluation.csv` with sampled bidirectional Chamfer distance, sampled Hausdorff maximum, sampled RMS, normalized error relative to original bounding-box diagonal, and mesh topology statistics (boundary edges, nonmanifold edges, duplicate/degenerate faces, watertightness, winding consistency and components).
- `results/bunny_runtime_vs_reduction.png`, `bunny_chamfer_vs_reduction.png`, `bunny_hausdorff_vs_reduction.png`.
- `results/bunny_comparison_wireframe.png`, `bunny_comparison_silhouette.png`, combining the 0/25/50/75/90% screenshots generated from OpenGL.

**Metric limitations:** Errors are estimated using 30,000 uniformly sampled surface points on each mesh and nearest-neighbor distances; `sampled_hausdorff` is not an exact Hausdorff bound. Sampling produces a nonzero baseline at 0% because the independent sample sets differ. Do not claim geometric error is exactly zero based on this estimate. The PNG comparison panels represent rendered screenshots generated on your system, not synthetic predicted mesh appearances.

## Outputs in `results/`

- `happy_qem_runtime.csv`: timing **mean, standard deviation, min, max, number of repetitions** and target/actual counts.
- `happy_qem_runtime_repeats.csv`: all five individual measured runs per level.
- `happy_reduction_0.ply`, `happy_reduction_25.ply`, ... `happy_reduction_90.ply`.
- `happy_reduction_XX_shaded.bmp`, `_wireframe.bmp`, `_silhouette.bmp`: five levels with consistent view and original model transform.
- `happy_qem_evaluation.csv`: counts, timing summary, geometric error mean/std, topology checks.
- `happy_qem_sampling_repeats.csv`: individual geometry error estimates.
- `happy_runtime_vs_reduction.png`, `happy_chamfer_vs_reduction.png`, `happy_hausdorff_vs_reduction.png`: charts with standard deviation error bars.
- `happy_comparison_shaded.png`, `happy_comparison_wireframe.png`, `happy_comparison_silhouette.png`: aligned visual comparison panels.

## Important changes and safeguards

- Fixed neighbor-adjacency bookkeeping: removing one triangle no longer deletes a shared adjacency used by another triangle; affected one-rings are reconstructed after contractions.
- Added a manifold link-condition rejection and a conservative boundary pinch check.
- Initialize all vertex positions before quadrics are assembled, including isolated vertices.
- Contractions are still edge-only (not arbitrary nonadjacent vertex-pair merges as in the complete Garland–Heckbert paper). Geometry/topology safeguards are conservative but do not constitute a formal topology-preservation proof.

## Quick acceptance checks

1. Build without errors and open the bunny model.
2. Press `S` repeatedly; verify a decreasing triangle count and no crashes/obvious folds.
3. Press `E`; check 5 PLY files, 10 BMP screenshots, and `bunny_qem_runtime.csv` appear in `results`.
4. Run the Python evaluator; check that all graphs and side-by-side PNG panels are generated.
5. Inspect `bunny_qem_evaluation.csv`: nonmanifold edges and duplicate faces should normally be 0 for the supplied manifold bunny. Compare reduction/error/time curves; high reductions will increase error.


## Note on models

Use `python tools\evaluate_meshes.py --model happy` when testing `models\happy.ply`. Outputs for separate models are named independently so one model does not overwrite another. Use `O` to restore the original mesh. The original repository's `build/` and `out/` directories contain machine-specific CMake caches and must not be reused; configure a new `build-windows/` directory.
