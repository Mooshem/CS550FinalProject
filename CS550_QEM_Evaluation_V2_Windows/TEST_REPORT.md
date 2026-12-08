# CS 550 QEM integration test report

This package combines the uploaded original Project_implementation (including glm, GLFW, and models) with the QEM evaluation update. It does not include the original macOS CMake cache/build artifacts.

## Reproduced original Happy Buddha issue

The original implementation's adjacency removal was unsafe when multiple faces supported an edge, and it had no manifold link-condition check. This could produce an invalid contraction and make build_edges report "non-manifold input" after simplification. The updated implementation rebuilds affected vertex adjacency and rejects contractions failing a link condition. These safeguards reduce this failure mode, but are not a general topology proof.

## Headless algorithm tests (Linux g++ C++14)

Compiled mesh.cpp, vertex.cpp, edge.cpp, triangle.cpp, and ply.c with glm includes, loaded mesh models, and independently simplified each from 100% to target face counts. All listed target levels were achieved without errors in the headless tests:

| Model | Original triangles | Tested reductions |
|---|---:|---|
| Bunny | 10000 | 25%, 50%, 75%, 90% |
| Happy Buddha | 20000 | 25%, 50%, 75%, 90% |
| Dragon | 20000 | 25%, 50%, 75%, 90% |
| Feline | 10000 | 25%, 50%, 75%, 90% |
| Sphere | 8192 | 25%, 50%, 75%, 90% |
| Torus | 864 | 25%, 50%, 75%, 90% |

Independent Happy Buddha PLY exports were also checked using the Python evaluation script at 0/25/50/75/90%. For each level: `nonmanifold_edges == 0` and `duplicate_faces == 0`. The automated surface-sampling distances are estimates and may not be monotonic due to sampling noise. 

## Limitations

Full GLFW/OpenGL interactive application build and framebuffer screenshot capture were not exercised in this Linux environment because OpenGL development headers are missing. Build and test on Windows using the commands in README_EVALUATION.md. Windows timings will differ from the headless Linux timings.

The evaluation script works for both Bunny and Happy Buddha. Run the correct --model parameter after pressing E in the application. E creates per-model results files so evaluations of different models do not overwrite each other.
