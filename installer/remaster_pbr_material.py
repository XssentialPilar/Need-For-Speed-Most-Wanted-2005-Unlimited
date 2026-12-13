"""Use FiDeSR to seed PBR-SR and to provide its offline multiview targets."""

import argparse
from collections import defaultdict
from hashlib import file_digest, sha256
import importlib.util
import inspect
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

import numpy as np
from PIL import Image

from remaster_texture_bank import (
    FIDESR_RECIPE, RESOURCE_LOCK, WORK, cached_fidesr_batch, fidesr_cache_path,
    fidesr_refinement, preserve_source_detail,
)


UPSTREAM = "f2faf0f1d9f85113e0c598cfdbcd68c5a24ebf97"
MAP_NAMES = ("texture_kd.png", "texture_ks.png", "texture_n.png")


def texture_paths(material):
    mesh = material / "mesh.obj"
    images = [material / "textures" / name for name in MAP_NAMES]
    missing = [str(path) for path in (mesh, *images) if not path.is_file()]
    if missing:
        raise ValueError("Missing calibrated PBR inputs: " + ", ".join(missing))
    dimensions = set()
    for path in images:
        with Image.open(path) as image:
            if image.mode not in {"RGB", "RGBA"}:
                raise ValueError(f"Expected an RGB material map in {path}")
            dimensions.add(image.size)
    if len(dimensions) != 1 or max(next(iter(dimensions))) > 2048:
        raise ValueError("The maps must share their UV resolution and fit within 8K after 4×")
    return mesh, images


def prepare_inputs(material, work, target):
    mesh, images = texture_paths(material)
    staged = target / "Paint-it"
    native, seed = staged / "native", staged / "seed"
    for side in (native, seed):
        (side / "textures").mkdir(parents=True, exist_ok=True)
        shutil.copyfile(mesh, side / "mesh.obj")
        for mtl in material.glob("*.mtl"):
            shutil.copyfile(mtl, side / mtl.name)
    for path in images:
        shutil.copyfile(path, native / "textures" / path.name)
    with Image.open(images[0]) as base, TemporaryDirectory(dir=work, prefix="pbr-albedo-") as tmp:
        base = base.convert("RGB")
        prior = fidesr_refinement(work, Path(tmp), base, False)
        with Image.open(prior) as restored:
            rgb = preserve_source_detail(base, restored.convert("RGB"), False)
        rgb.save(seed / "textures" / images[0].name)
        rgb.save(seed / "sr_kd_output.png")
    for path in images[1:]:
        with Image.open(path) as native_map:
            enlarged = native_map.convert("RGB").resize(rgb.size, Image.Resampling.BICUBIC)
        if path.name == "texture_n.png":
            vectors = np.asarray(enlarged, dtype=np.float32) / 127.5 - 1
            length = np.linalg.norm(vectors, axis=-1, keepdims=True)
            vectors /= np.maximum(length, 1e-6)
            enlarged = Image.fromarray(np.rint((vectors + 1) * 127.5).clip(0, 255).astype(np.uint8))
        enlarged.save(seed / "textures" / path.name)
    return native, seed


def enhance_cache(source, target, work):
    import torch

    capture = torch.load(source, map_location="cpu", weights_only=True)
    targets = []
    pending = {}
    for lighting, views in capture.items():
        for number, camera in sorted(views.items()):
            view = camera["LQ_image"]
            if view.ndim != 3 or view.shape[0] != 3 or not view.isfinite().all():
                raise ValueError(f"Invalid RGB view {lighting}/{number}")
            rgb = view.float().clamp(0, 1).mul(255).round().byte().permute(1, 2, 0).numpy()
            original = Image.fromarray(rgb)
            path = fidesr_cache_path(work, original, False)
            targets.append((camera, path, original))
            if not path.is_file():
                pending[path] = original
    if not targets:
        raise ValueError("The cache contains no rendered views")
    cached_fidesr_batch(work, work, pending)
    for camera, path, original in targets:
        with Image.open(path) as model:
            if model.size != (original.width * 4, original.height * 4):
                raise ValueError(f"Invalid FiDeSR view cached in {path}")
            rgb = preserve_source_detail(original, model.convert("RGB"), False)
        target_view = torch.from_numpy(np.array(rgb)).permute(2, 0, 1).float().div_(255)
        camera["HQ_image"] = target_view
    target.parent.mkdir(parents=True, exist_ok=True)
    temp = target.with_suffix(".pending")
    torch.save(capture, temp)
    temp.replace(target)
    print(f"FiDeSR generated {len(targets)} PBR-SR view targets", flush=True)


class CaptureComplete(Exception):
    pass


class CaptureOnly:
    def __init__(self):
        self.args = SimpleNamespace()

    def run_single(self, lq, noise_map=None):
        if noise_map is not None:
            raise ValueError("FiDeSR view capture does not use DiffBIR's noise maps")
        # The renderer records the real input and camera data beside this temporary value.
        return lq.detach().clamp(0, 1).mul(255), "", ""


class VerifiedCacheOnly(CaptureOnly):
    def run_single(self, *_args, **_kwargs):
        raise RuntimeError("The FiDeSR view cache is missing or incomplete")


def load_calibrated_obj(path, device):
    """Read the positions and UV topology consumed by the pinned renderer."""
    import torch

    positions, uvs, faces, uv_faces = [], [], [], []

    def index(value, size):
        number = int(value)
        result = number - 1 if number > 0 else size + number
        if not number or not 0 <= result < size:
            raise ValueError(f"Invalid OBJ index in {path}")
        return result

    for line in Path(path).read_text(encoding="utf-8").splitlines():
        tag, *values = line.partition("#")[0].split() or ("",)
        if tag == "v":
            positions.append([float(x) for x in values[:3]])
        elif tag == "vt":
            uvs.append([float(x) for x in values[:2]])
        elif tag == "f":
            if len(values) != 3:
                raise ValueError(f"Expected a triangulated OBJ with authored UVs in {path}")
            parts = [corner.split("/") for corner in values]
            if any(len(corner) < 2 or not corner[1] for corner in parts):
                raise ValueError(f"OBJ face lacks a UV index in {path}")
            faces.append([index(corner[0], len(positions)) for corner in parts])
            uv_faces.append([index(corner[1], len(uvs)) for corner in parts])
    if not positions or not uvs or not faces:
        raise ValueError(f"OBJ geometry or UVs are empty in {path}")
    points = torch.tensor(positions, dtype=torch.float32, device=device)
    texcoords = torch.tensor(uvs, dtype=torch.float32, device=device)
    if not points.isfinite().all() or not texcoords.isfinite().all():
        raise ValueError(f"OBJ contains non-finite coordinates in {path}")
    return points, SimpleNamespace(verts_idx=torch.tensor(faces, device=device),
                                   textures_idx=torch.tensor(uv_faces, device=device)), SimpleNamespace(verts_uvs=texcoords)


def load_pbr_module(name, file, changes, bindings=None):
    source = file.read_text(encoding="utf-8")
    for original, replacement in changes.items():
        if source.count(original) != 1:
            raise RuntimeError(f"The pinned PBR-SR entry points changed in {file.name}")
        source = source.replace(original, replacement)
    spec = importlib.util.spec_from_file_location(name, file)
    module = importlib.util.module_from_spec(spec)
    module.__dict__.update(bindings or {})
    sys.modules[name] = module
    exec(compile(source, str(file), "exec"), module.__dict__)
    return module


def run_stage(repo, stage, flags):
    os.chdir(repo)
    sys.path.insert(0, str(repo))
    import torch

    budget = int(os.environ["MW_PBR_CUDA_BUDGET"])
    torch.cuda.set_per_process_memory_fraction(min(1.0, budget / torch.cuda.get_device_properties(0).total_memory))
    if "--no_evaluation" not in flags:
        raise ValueError("The offline material bridge expects evaluation to be disabled")
    utility_changes = {
        "\nlpips = torchmetrics.image.lpip.LearnedPerceptualImagePatchSimilarity(net_type='vgg').to(device)\n":
        "\nlpips = None\n",
    }
    if importlib.util.find_spec("pytorch3d") is None:
        utility_changes["from pytorch3d.io import load_obj, save_obj"] = "# OBJ loader supplied by the material bridge"
    load_pbr_module("pbr_sr.utils", repo / "pbr_sr" / "utils.py", utility_changes,
                    {"load_obj": load_calibrated_obj})
    export_anchor = "      ### Baseline: use image interpolation to upsample PBR maps"
    export = """      if step <= 0:
            raise RuntimeError("PBR-SR did not optimize any views")
      with torch.no_grad():
            mesh_srpbr.material = Material({
                  'bsdf': 'pbr',
                  'kd': Texture2D(sr_kd_map_tensor_.detach(), min_max=[kd_min, kd_max]),
                  'ks': Texture2D(torch.cat([sr_occlusion_tensor_, sr_roughness_tensor_, sr_matellic_tensor_], dim=-1).detach(), min_max=[ks_min, ks_max]),
                  'normal': Texture2D(sr_n_map_tensor_.detach(), min_max=[nrm_min, nrm_max]),
            })
            combined_dir = os.path.join(args.out_dir, 'final')
            os.makedirs(combined_dir, exist_ok=True)
            write_obj(combined_dir, mesh_srpbr)
            print(f'Exported combined material after {step} optimization steps: {combined_dir}', flush=True)
"""
    upstream = load_pbr_module("run_pbr_sr", repo / "run_pbr_sr.py", {
        "from DISTS_pytorch import DISTS\ncalculate_dists = DISTS()": "calculate_dists = None",
        "                        # evaluate training results\n                        if mesh_gt is not None:":
        "                        # evaluate training results\n                        if mesh_gt is not None and not args.no_evaluation:",
        export_anchor: export + export_anchor,
    })
    from nvdiff_render.renderutils import ops

    # Current PyTorch returns the loaded extension without installing it on sys.path.
    plugin = inspect.getsource(ops._get_plugin)
    old_import = "    import renderutils_plugin\n    _cached_plugin = renderutils_plugin\n"
    load = "    torch.utils.cpp_extension.load("
    if plugin.count(old_import) != 1 or plugin.count(load) != 1:
        raise RuntimeError("The pinned PBR-SR CUDA plugin entry point has changed")
    plugin = plugin.replace(old_import, "").replace(load, "    _cached_plugin = torch.utils.cpp_extension.load(")
    exec(compile(plugin, ops.__file__, "exec"), ops.__dict__)

    # The pinned upstream uses uname only to name its log lines on Windows.
    if not hasattr(os, "uname"):
        from platform import uname

        host = uname()
        os.uname = lambda: host
    def setup_priors(_args, _device):
        # Reuse the upstream offline supervision slot without loading its DiffBIR weights.
        prior = CaptureOnly() if stage == "capture" else VerifiedCacheOnly()
        return defaultdict(lambda: None, DiffBIR_loop=prior)

    def capture_finished(_frames, path, **_options):
        if Path(path).name == "LR_video.mp4":
            raise CaptureComplete

    upstream.setup_sr_backends = setup_priors
    if stage == "capture":
        upstream.save_video = capture_finished
    sys.argv = [str(repo / "run_pbr_sr.py"), *flags]
    try:
        upstream.main(upstream.parse_args())
    except CaptureComplete:
        if stage != "capture":
            raise
        return
    if stage == "capture":
        raise RuntimeError("PBR-SR exited before recording the offline cache")


def pipeline(args):
    work = args.work.resolve()
    sys.path.insert(0, str(RESOURCE_LOCK))
    if args.views_cache:
        enhance_cache(args.views_cache.resolve(), args.out.resolve(), work)
        return
    material = args.material.resolve()
    repo = work / "PBR-SR"
    runtime = work / "pbr-runtime"
    env = dict(os.environ)
    packages = runtime / "python"
    if packages.is_dir():
        env["PYTHONPATH"] = os.pathsep.join(filter(None, [str(packages), env.get("PYTHONPATH")]))
    cuda = runtime / "cuda-12.8"
    if (cuda / "bin" / "nvcc.exe").is_file():
        env.update(CUDA_HOME=str(cuda), CUDA_PATH=str(cuda),
                   TORCH_EXTENSIONS_DIR=str(runtime / "torch-extensions"))
        env["PATH"] = os.pathsep.join(filter(None, [str(cuda / "bin"), env.get("PATH")]))
    required = ["nvdiffrast", "torchmetrics", "trimesh", "tensorboard", "pandas", "imageio", "cv2"]
    pbr_python = str(args.pbr_python.resolve()) if args.pbr_python else sys.executable
    probe = "import importlib.util, sys; print(' '.join(m for m in sys.argv[1:] if not importlib.util.find_spec(m)))"
    missing = subprocess.check_output([pbr_python, "-c", probe, *required], text=True, env=env).split()
    if missing:
        raise RuntimeError("PBR-SR runtime missing: " + ", ".join(missing))
    mesh, images = texture_paths(material)
    commit = subprocess.check_output(["git", "-C", str(repo), "rev-parse", "HEAD"], text=True).strip()
    if commit != UPSTREAM:
        raise RuntimeError(f"The offline PBR bridge was checked against {UPSTREAM}, got {commit}")
    key = sha256(FIDESR_RECIPE + f"offline-v1/{commit}/{args.views}/{args.render_res}".encode("ascii"))
    for path in (mesh, *images):
        with path.open("rb") as data:
            key.update(file_digest(data, "sha256").digest())
    run = args.out.resolve() / key.hexdigest()[:20]
    native, seed = prepare_inputs(material, work, run)
    raw, ready = run / "raw-views", run / "fidesr-views"
    flags = [
        "--data_dir", seed.as_posix(), "--LR_data_dir", native.as_posix(),
        "--out_dir", (run / "material").as_posix(),
        "--kd_init_method", "read", "--ks_init_method", "US_bicubic",
        "--n_init_method", "US_bicubic_normalize", "--pbr_sr_scale", "4",
        "--img_sr_model", "DiffBIR_x4", "--diffbir_start_point_type", "cond",
        "--img_sr_prompt", "pbr", "--pseudo_gt_type", "bigSRdown",
        "--envmap_train_num", "1", "--views_used", str(args.views),
        "--circle_n_view", str(args.views), "--render_res", str(args.render_res),
        "--cam_big_upscale", "1", "--cams_bs", "1", "--no_evaluation", "--logging", "False",
        "--n_iter", str(args.iterations), "--n_epoch", str((args.iterations + args.views - 1) // args.views),
    ]
    from resources import gpu_turn

    child = [pbr_python, "-u", str(Path(__file__).resolve())]

    def pbr_stage(phase, cache_dir):
        stage_flags = flags.copy()
        if phase == "_optimize":
            stage_flags[stage_flags.index("--cam_big_upscale") + 1] = "4"
        with gpu_turn(RESOURCE_LOCK, "texture") as budget:
            stage_env = dict(env, MW_PBR_CUDA_BUDGET=str(budget))
            subprocess.run([*child, phase, str(repo), *stage_flags,
                            "--render_cache_dir", cache_dir.as_posix()], env=stage_env, check=True)

    caches = list(raw.glob("MESH_*.pt"))
    if not caches:
        pbr_stage("_capture", raw)
        caches = list(raw.glob("MESH_*.pt"))
    if len(caches) != 1:
        raise RuntimeError(f"Expected one verified PBR camera cache under {raw}")
    final_cache = ready / caches[0].name
    if not final_cache.exists():
        enhance_cache(caches[0], final_cache, work)
    pbr_stage("_optimize", ready)
    exported = run / "material" / "final"
    if not (exported / "mesh.obj").is_file() or len(list(exported.glob("texture_*.png"))) < 3:
        raise RuntimeError(f"PBR-SR exited without its material maps in {exported}")


def main():
    if len(sys.argv) > 2 and sys.argv[1] in {"_capture", "_optimize"}:
        run_stage(Path(sys.argv[2]).resolve(), sys.argv[1][1:], sys.argv[3:])
        return
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--material", type=Path, help="Calibrated mesh.obj and textures directory")
    source.add_argument("--views-cache", type=Path, help="Existing PBR-SR cache with native camera renders")
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--work", type=Path, default=WORK)
    parser.add_argument("--pbr-python", type=Path, help="Interpreter for the isolated PBR-SR environment")
    parser.add_argument("--views", choices=range(8, 33), default=12, type=int)
    parser.add_argument("--render-res", choices=(128, 192, 256), default=128, type=int)
    parser.add_argument("--iterations", type=int, default=1200)
    args = parser.parse_args()
    if args.iterations < 1:
        parser.error("--iterations must be positive")
    try:
        pipeline(args)
    except (ValueError, RuntimeError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
