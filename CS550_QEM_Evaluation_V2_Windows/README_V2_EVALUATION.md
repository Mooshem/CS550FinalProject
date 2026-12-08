# CS 550 — QEM evaluation v2 (December 2026)

This release keeps the existing edge-contraction QEM engine and Project 1 controls. It adds **repeated timing**, **repeated geometric sampling**, **shaded renders**, and **fixed-camera/model-transform comparisons**. Results are calculated from the independent 0/25/50/75/90% simplifications of the original input mesh.

## Windows commands (x64 Native Tools Command Prompt)

Open the folder containing this README and `CMakeLists.txt`:

```cmd
cmake -S . -B build-windows-v2 -A x64
cmake --build build-windows-v2 --config Release
build-windows-v2\Release\learnply2.exe models\happy.ply
```

Press `E` **once** to run the complete evaluation. Wait for `[EVAL] Done` in the console. For each target reduction, the program runs QEM **five independent times**, excluding mesh loading, export, rendering, and screenshot capture from its timers. Only the first run is exported. Results include mean, sample standard deviation, min/max, and the individual runtimes.

Press `1` for wireframe, `2` for edge-based silhouette, `3` for **shaded surface**, `S` to simplify ~10% more, `O` to reload original geometry, `R` to reset the camera, `Esc` to quit.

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

For the other models, run the C++ program with `models\bunny.ply` and press `E`, then use `--model bunny`. Repeat as needed for `dragon`, `feline`, etc.

## Outputs in `results/`

- `happy_qem_runtime.csv`: timing **mean, standard deviation, min, max, number of repetitions** and target/actual counts.
- `happy_qem_runtime_repeats.csv`: all five individual measured runs per level.
- `happy_reduction_0.ply`, `happy_reduction_25.ply`, ... `happy_reduction_90.ply`.
- `happy_reduction_XX_shaded.bmp`, `_wireframe.bmp`, `_silhouette.bmp`: five levels with consistent view and original model transform.
- `happy_qem_evaluation.csv`: counts, timing summary, geometric error mean/std, topology checks.
- `happy_qem_sampling_repeats.csv`: individual geometry error estimates.
- `happy_runtime_vs_reduction.png`, `happy_chamfer_vs_reduction.png`, `happy_hausdorff_vs_reduction.png`: charts with standard deviation error bars.
- `happy_comparison_shaded.png`, `happy_comparison_wireframe.png`, `happy_comparison_silhouette.png`: aligned visual comparison panels.

## Scientific interpretation and limitations

- Geometric errors are symmetric **point-sample-to-point-sample nearest-neighbor approximations**, not exact point-to-triangle surface distances or certified Hausdorff bounds. Their magnitude has a **sampling-resolution floor**. More sample points reduce this effect; repeated sampling reveals variability but does not eliminate systematic sampling bias. The original-vs-original point is defined as exactly 0 (identity), unlike independent sampling estimates.
- The geometric chart error bars show **sample standard deviation across independent resamplings**. Timing chart error bars show sample standard deviation across **five independent simplification runs**; neither is a confidence interval.
- `watertight`, `winding_consistent`, `boundary_edges`, `nonmanifold_edges`, `duplicate_faces`, `degenerate_faces`, and `components` check important mesh properties, but **no self-intersection analysis** is performed. Topological validity for all possible meshes is not proven.
- The `silhouette` renderer shows front/back edge transitions, so sparse lines are expected. **Use the shaded panels** to judge visual surface fidelity.
- The QEM method implements **edge-only** candidate contractions, not the paper's general nonadjacent vertex-pair aggregation.
- Model transforms in screenshots are held to the original mesh to avoid independently rescaling every simplified version.
- Timing depends on computer/compiler and differs from the earlier results. The full interactive Windows build and framebuffer screenshots must be tested on your Windows system; headless tests do not verify them.

## Verification performed here

- `src/mesh.cpp` passed C++14 syntax checking.
- The headless C++ QEM implementation compiled and simplified Happy Buddha independently at 25%, 50%, 75%, and 90% to 15,000, 10,000, 5,000, and 2,000 triangles, respectively.
- The Python evaluation script executed against those Happy Buddha exports with 1,000 samples and 2 repetitions for a quick smoke test and reported zero nonmanifold edges at each level.
- Windows OpenGL application rendering, five-run timing, and shaded screenshots were **not** executable in this Linux container (OpenGL development headers unavailable). Run the commands above on Windows for those validations.
