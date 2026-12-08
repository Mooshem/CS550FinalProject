"""Evaluate exported QEM meshes; geometry sampling is repeated and reproducible."""
import argparse
import csv
from pathlib import Path
import numpy as np
import trimesh
from scipy.spatial import cKDTree
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
LEVELS = (0, 25, 50, 75, 90)

def surface_samples(mesh, count, seed):
    rng = np.random.default_rng(seed)
    tri = np.asarray(mesh.triangles, dtype=np.float64)
    areas = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) * 0.5
    if not np.isfinite(areas).all() or areas.sum() <= 0:
        raise ValueError('Invalid or zero-area surface')
    faces = tri[rng.choice(len(tri), count, p=areas / areas.sum())]
    u = np.sqrt(rng.random(count))
    v = rng.random(count)
    return ((1-u)[:, None] * faces[:, 0] + (u*(1-v))[:, None] * faces[:, 1]
            + (u*v)[:, None] * faces[:, 2])

def topology(mesh):
    faces = np.asarray(mesh.faces, dtype=np.int64)
    sf = np.sort(faces, axis=1)
    edges = np.concatenate((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]))
    _, counts = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    return dict(boundary_edges=int((counts == 1).sum()), nonmanifold_edges=int((counts > 2).sum()),
                duplicate_faces=int(len(faces) - len(np.unique(sf, axis=0))),
                degenerate_faces=int((mesh.area_faces < 1e-12).sum()),
                watertight=bool(mesh.is_watertight), winding_consistent=bool(mesh.is_winding_consistent),
                components=int(len(mesh.split(only_watertight=False))))

def error_repetitions(reference, simplified, samples, repeats, seed, same_mesh=False):
    if same_mesh:
        return np.zeros((repeats, 3), dtype=float)
    results = []
    for repeat in range(repeats):
        a = surface_samples(reference, samples, seed + 101*repeat)
        b = surface_samples(simplified, samples, seed + 101*repeat + 23)
        da = cKDTree(b).query(a, workers=-1)[0]
        db = cKDTree(a).query(b, workers=-1)[0]
        # Symmetric point-sample-to-point-sample estimates, NOT exact surface errors.
        results.append(((da.mean()+db.mean())/2, max(da.max(), db.max()),
                        np.sqrt((np.mean(da**2)+np.mean(db**2))/2)))
    return np.asarray(results)

def composite_screenshots(results_dir, model):
    for mode in ('shaded', 'wireframe', 'silhouette'):
        paths = [results_dir / f'{model}_reduction_{pct}_{mode}.bmp' for pct in LEVELS]
        if not all(p.exists() for p in paths):
            print(f'[INFO] Skipping {mode} contact sheet (missing screenshots)')
            continue
        images = [Image.open(p).convert('RGB') for p in paths]
        width = 420
        height = round(images[0].height * width / images[0].width)
        banner = 38
        canvas = Image.new('RGB', (width * len(images), height + banner), 'white')
        draw = ImageDraw.Draw(canvas)
        for i, (im, pct) in enumerate(zip(images, LEVELS)):
            canvas.paste(im.resize((width, height), Image.Resampling.LANCZOS), (i*width, banner))
            draw.text((i*width + 15, 12), f'{pct}% triangle reduction', fill=(0, 0, 0))
        out = results_dir / f'{model}_comparison_{mode}.png'
        canvas.save(out)
        print('Saved:', out)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--model', default='bunny')
    parser.add_argument('--samples', type=int, default=30000)
    parser.add_argument('--repeats', type=int, default=5, help='Independent surface-sampling repetitions')
    parser.add_argument('--seed', type=int, default=550)
    parser.add_argument('--results-dir', type=Path, default=ROOT / 'results')
    args = parser.parse_args()
    if args.samples < 100 or args.repeats < 1:
        parser.error('--samples must be >= 100 and --repeats must be >= 1')
    model = Path(args.model).stem
    results_dir = args.results_dir.resolve()
    source = results_dir / f'{model}_qem_runtime.csv'
    if not source.is_file():
        raise SystemExit(f'Runtime CSV missing: {source}. Run the C++ viewer and press E first.')
    with source.open(newline='') as f:
        times = {int(r['reduction_target_pct']): r for r in csv.DictReader(f)}
    orig_file = results_dir / f'{model}_reduction_0.ply'
    if not orig_file.is_file():
        raise SystemExit(f'Original mesh export missing: {orig_file}')
    original = trimesh.load(orig_file, force='mesh', process=False)
    diagonal = float(np.linalg.norm(original.bounds[1] - original.bounds[0]))
    if diagonal <= 0:
        raise SystemExit('Original bounding box has zero diagonal')
    records = []
    raw_errors = []
    for pct in LEVELS:
        path = results_dir / f'{model}_reduction_{pct}.ply'
        if not path.is_file() or pct not in times:
            raise SystemExit(f'Missing export or runtime record for {pct}%: {path}')
        mesh = original if pct == 0 else trimesh.load(path, force='mesh', process=False)
        metrics = error_repetitions(original, mesh, args.samples, args.repeats,
                                    args.seed + pct * 10000, same_mesh=pct == 0)
        means = metrics.mean(axis=0)
        stds = metrics.std(axis=0, ddof=1) if args.repeats > 1 else np.zeros(3)
        names = ('sampled_chamfer', 'sampled_hausdorff', 'sampled_rms')
        entry = times[pct]
        row = dict(target_pct=pct, actual_reduction_pct=float(entry['actual_reduction_pct']),
                   original_faces=int(entry['original_faces']), target_faces=int(entry['target_faces']),
                   actual_faces=len(mesh.faces), vertices=len(mesh.vertices), edges=int(entry['actual_edges']),
                   runtime_mean_ms=float(entry['qem_time_ms']),
                   runtime_std_ms=float(entry.get('runtime_std_ms', '0')),
                   runtime_repeats=int(entry.get('runtime_repeats', '1')),
                   sample_repeats=args.repeats, samples_per_mesh=args.samples, seed=args.seed)
        for idx, key in enumerate(names):
            row[key] = float(means[idx])
            row[key+'_std'] = float(stds[idx])
            row[key+'_pct_diagonal'] = float(means[idx]/diagonal*100)
            row[key+'_std_pct_diagonal'] = float(stds[idx]/diagonal*100)
        row.update(topology(mesh))
        records.append(row)
        for rep, errors in enumerate(metrics, 1):
            raw_errors.append(dict(target_pct=pct, repeat=rep, **dict(zip(names, errors))))
        print(f'{pct:>2}% | triangles {len(mesh.faces):>6} | '
              f'QEM {row["runtime_mean_ms"]:.2f} ± {row["runtime_std_ms"]:.2f} ms | '
              f'Chamfer {row["sampled_chamfer_pct_diagonal"]:.4f} ± '
              f'{row["sampled_chamfer_std_pct_diagonal"]:.4f}% diagonal | '
              f'nonmanifold {row["nonmanifold_edges"]}')
    for name, data in ((f'{model}_qem_evaluation.csv', records),
                       (f'{model}_qem_sampling_repeats.csv', raw_errors)):
        out = results_dir / name
        with out.open('w', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=list(data[0]))
            writer.writeheader()
            writer.writerows(data)
        print('Saved:', out)
    x = [row['actual_reduction_pct'] for row in records]
    charts = (
        ('runtime_mean_ms', 'runtime_std_ms', 'QEM runtime (ms)', 'runtime_vs_reduction.png'),
        ('sampled_chamfer_pct_diagonal', 'sampled_chamfer_std_pct_diagonal',
         'Sampled Chamfer (% bounding-box diagonal)', 'chamfer_vs_reduction.png'),
        ('sampled_hausdorff_pct_diagonal', 'sampled_hausdorff_std_pct_diagonal',
         'Sampled Hausdorff (% bounding-box diagonal)', 'hausdorff_vs_reduction.png'))
    for value, error, ylabel, name in charts:
        fig, ax = plt.subplots(figsize=(7.5, 4.8))
        ax.errorbar(x, [r[value] for r in records], yerr=[r[error] for r in records],
                    marker='o', capsize=4)
        ax.set(xlabel='Actual triangle reduction (%)', ylabel=ylabel,
               title=f'QEM simplification — {model}')
        ax.grid(alpha=0.25)
        fig.tight_layout()
        fig.savefig(results_dir / f'{model}_{name}', dpi=180)
        plt.close(fig)
    composite_screenshots(results_dir, model)
    print('IMPORTANT: point-sampled distances have a sampling-resolution floor; error bars are')
    print('sample-to-sample standard deviations, not accuracy bounds or confidence intervals.')
    print('The 0% point is defined as identical-mesh error (zero). No self-intersection test is performed.')

if __name__ == '__main__':
    main()
