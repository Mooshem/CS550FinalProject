# HW1 — Mesh Viewing and QEM Simplification

This version adds interactive triangle-mesh simplification using the core
**Quadric Error Metrics (QEM)** method from:

> Michael Garland and Paul S. Heckbert, “Surface Simplification Using Quadric
> Error Metrics,” SIGGRAPH 1997, pp. 209–216.
> https://doi.org/10.1145/258734.258849

The simplifier changes the mesh geometry and removes triangles. It does not
just scale the object or move the camera farther away.

## Controls

| Input | Action |
|---|---|
| Left mouse button + drag | Rotate the model |
| `1` | Wireframe rendering |
| `2` | Silhouette rendering |
| `S` | Simplify the mesh by approximately 10% of its current triangle count |
| `R` | Reset the camera |
| `Esc` | Exit |

Press `S` repeatedly to progressively reduce the model. Simplification stops
when the mesh reaches four triangles or when no further valid contraction can
be found. The simplification is destructive for the current run: `R` resets
the camera, not the original mesh. Restart the program to reload the original
model.

## What was implemented

### 1. Per-vertex error quadrics

For every input triangle, the code computes its normalized plane equation
`p = (a, b, c, d)`. It adds the plane quadric `p * transpose(p)` to each of the
triangle's three vertices. A vertex quadric therefore summarizes the squared
distance error relative to the planes of its incident faces.

A contraction combines the two endpoint quadrics by addition:

`Qnew = Qkeep + Qremove`

The implementation uses a 4×4 `glm::dmat4` for clarity. The matrix is
symmetric, so it contains the same ten independent values described in the
paper.

### 2. Contraction cost and target position

For a candidate pair, the combined quadric defines the error function
`v' * Qnew * v`, where `v = (x, y, z, 1)`.

The code solves the upper-left 3×3 linear system to find the position that
minimizes this quadratic error. If the system is singular (which commonly
happens around planar regions), it finds the best point on the segment between
the endpoints. It then compares that point with both endpoints and the
midpoint, selecting the lowest-error choice.

### 3. Priority queue

Candidate contractions are stored in a min-cost priority queue. The lowest
estimated-error contraction is processed first. Version counters invalidate
old queue entries after a vertex has moved or been removed, avoiding the need
to search the entire queue to delete stale candidates.

After a contraction, the implementation updates the affected faces and
adjacency information, combines the endpoint quadrics, and adds new
contraction candidates around the surviving vertex.

### 4. Boundary constraints

Open boundary edges receive additional constraint quadrics. For each boundary
edge, the code constructs a plane perpendicular to its adjacent face and
passing through the edge. The plane quadric is added to the endpoint quadrics
with a large weight (`1000`) to discourage contractions that move the
boundary away from its original position.

### 5. Face inversion checks

Before accepting a contraction, the code checks the affected triangles. It
rejects a contraction if a surviving triangle would become degenerate or
reverse its normal direction. This helps avoid visible folds and flipped
faces.

### 6. Rebuilding the render mesh

After simplification, the indexed working mesh is converted back into the
project's existing `Vertex`, `Triangle`, and `Edge` objects. Normals,
centroid, bounding radius, and the model matrix are recomputed. The existing
wireframe and silhouette renderers therefore continue to use the same mesh
interface.

### 7. Keyboard integration

`S` in `src/main.cpp` requests a target of 90% of the current triangle count.
`Mesh::simplify()` in `src/mesh.cpp` runs contractions until it reaches that
target or runs out of valid candidates. The model is then redrawn.

## Scope and differences from the full paper

This is a practical implementation of the paper's QEM contraction framework,
adapted to the supplied homework mesh data structures.

- **Edge contractions only:** The paper's general algorithm permits arbitrary
  vertex-pair contractions, including contractions between disconnected
  regions. This project version restricts candidates to existing mesh edges
  (equivalent to the paper's `t = 0` valid-pair threshold). It therefore does
  not implement aggregation of disconnected components.
- **Topology representation:** The homework's `Edge` class stores at most two
  adjacent triangles, so the rebuilt display mesh retains that data-structure
  limitation.
- **Error guarantees:** QEM is an error heuristic, not a strict global
  Hausdorff-distance bound. The boundary penalty and normal-flip checks are
  practical safeguards, not a proof of a maximum geometric deviation.
- **Interaction:** The implementation performs a simplification batch when
  `S` is pressed; it does not yet expose a progressive-mesh undo sequence or
  a slider for selecting arbitrary levels of detail.

These choices keep the implementation compatible with the supplied project
while implementing the central quadric-error contraction method.

## Build

Requirements: CMake, a C++14 compiler, and OpenGL development libraries.

From the directory containing this `README.md`:

```bash
cmake -S . -B build
cmake --build build
```

Run the executable with a PLY model path. For example:

```bash
./build/learnply2 models/bunny.ply
```

The executable location may differ by platform or generator.

## Validation notes

The QEM implementation in `src/mesh.cpp` passed a standalone C++14
syntax-only compile and a small runtime smoke test (the supplied cube mesh was
reduced from 12 to 4 triangles). A runtime test on the supplied bunny mesh
also reduced its 10,000 triangles to 9,000 in approximately 0.12 seconds in
the test environment.

A full application build could not be completed in the provided build
environment because OpenGL development headers and libraries were not
installed. Build and run the complete GLFW/OpenGL application on a machine
with the required OpenGL development dependencies before submission.
