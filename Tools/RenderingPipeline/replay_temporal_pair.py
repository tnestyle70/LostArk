"""Run an explicitly registered, external XMX D3D12 generator on one recorded frame pair."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image

from analyze_temporal_pair import estimate_image_motion, load_dds, load_frame, reproject


def check_provider(generator):
    # 배포 해시와 실제로 빌드된 host 해시를 둘 다 대조해야 실행 결과에 동일 generator 버전을 기록할 수 있다.
    fixed = {
        "renodx-mfgunlock.addon64": "05e83998d98b5fcc888aab6036a3ed37cc077857eb86b6544781921a959cea3a",
        "libxess_fg.dll": "ec5e0c65e075570c6ede72618bb666d0be0c2e10b2ea9762c0fe8cb8e375ab27",
        "libxell.dll": "d2030dcd694fda8f2ec7e044b13e6db8f0b56d4ba9113a5efad334e3f3ded8c7",
    }
    manifest = json.loads((generator.parent / "provider.json").read_text(encoding="utf-8"))
    if generator.name != "XmxReplayHost.exe" or any(manifest.get(k) != v for k, v in fixed.items()):
        raise ValueError("Expected the registered 1.8.0 research provider")
    for name in [*fixed, generator.name]:
        actual = hashlib.sha256((generator.parent / name).read_bytes()).hexdigest()
        if actual != manifest[name]:
            raise ValueError(f"Provider SHA-256 mismatch: {name}")
    return {k: manifest[k] for k in [*fixed, generator.name]}


def prepare_capture(source, pack):
    previous, vp0, z0, gray0 = load_frame(source, 0)
    current, vp1, z1, gray1 = load_frame(source, 1)
    width, height = current["width"], current["height"]
    if previous["frameId"] + 1 != current["frameId"] or z0.shape != z1.shape or previous["level"] != current["level"]:
        raise ValueError("Frame IDs, extents or world identity do not match")
    camera, visible = reproject(z1, z0, np.linalg.solve(vp1, vp0))
    flow, confident = estimate_image_motion(gray1, gray0)
    motion = np.where(confident[:, :, None], flow, camera)
    if not np.isfinite(motion).all() or np.max(np.abs(motion)) > 65504:
        raise ValueError("Motion estimate outside RG16_FLOAT range")
    (pack / "dimensions.txt").write_text(f"{width} {height}\n", encoding="ascii")
    for i, (meta, depth) in enumerate(((previous, z0), (current, z1))):
        load_dds(source / f"{i}-color.dds", width, height, False).tofile(pack / f"{i}.rgba")
        depth.astype("<f4").tofile(pack / f"{i}.r32")
        vector = motion if i else np.zeros_like(motion)
        vector.astype("<f2").tofile(pack / f"{i}.rg16")
        np.asarray(meta["projection"], dtype="<f4").tofile(pack / f"{i}.projection")
    return {"width": width, "height": height, "previousFrame": previous["frameId"], "currentFrame": current["frameId"],
            "validImageFlowFraction": float(confident.mean()), "validCameraFraction": float(visible.mean()),
            "motion": "Texture + round-trip checked optical flow, then depth-checked static reprojection, then zero."}


def run(args):
    output = args.output.absolute()
    if output.exists():
        raise FileExistsError(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    # 모든 GPU output과 PNG가 완성되기 전에는 최종 경로를 노출하지 않는다.
    staged = Path(tempfile.mkdtemp(dir=output.parent, prefix=output.name + ".partial-"))
    try:
        generator = args.generator.resolve(strict=True)
        provider = check_provider(generator)
        with tempfile.TemporaryDirectory(dir=staged) as tmp:
            if args.capture:
                pack = Path(tmp)
                meta = prepare_capture(args.capture, pack)
            else:
                pack = args.sample.resolve(strict=True)
                width, height = map(int, (pack / "dimensions.txt").read_text(encoding="ascii").split())
                meta = {"width": width, "height": height, "motion": "Provided by the precomputed model sample."}
            if not (0 < meta["width"] <= 8192 and 0 < meta["height"] <= 8192):
                raise ValueError("Generator supports up to 8192 pixels per axis")
            command = [str(generator), str(args.multiplier), str(pack)]
            with (staged / "generator.log").open("wb") as log:
                subprocess.run(command, cwd=staged, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180)
        names = ["input0", *[f"generated{i}" for i in range(1, args.multiplier)], "input1"]
        hashes = {}
        for name in names:
            raw = staged / f"x{args.multiplier}-{name}.rgba"
            size = meta["width"], meta["height"]
            if raw.stat().st_size != size[0] * size[1] * 4:
                raise ValueError(f"Invalid RGBA output size: {name}")
            pixels = raw.read_bytes()
            hashes[name] = hashlib.sha256(pixels).hexdigest()
            Image.frombytes("RGBA", size, pixels).save(raw.with_suffix(".png"))
        if len(set(hashes.values())) != len(hashes):
            raise ValueError("Frame pair contains duplicate pixel readbacks; distinct interpolation could not be verified.")
        meta["sha256"] = hashes
        meta["providerSha256"] = provider
        meta.update(multiplier=args.multiplier, interpolatedFrames=args.multiplier - 1,
                    source=str((args.capture or args.sample).resolve()),
                    presentation="Offline GPU replay. No swap chain, frame pacing or latency measurement.")
        (staged / "replay.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
        staged.rename(output)
    except Exception as error:
        (staged / "failure.txt").write_text(str(error), encoding="utf-8")
        failed = output.with_name(output.name + ".failed")
        if not failed.exists():
            staged.rename(failed)
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--capture", type=Path)
    inputs.add_argument("--sample", type=Path)
    parser.add_argument("--generator", required=True, type=Path)
    parser.add_argument("--multiplier", required=True, type=int, choices=range(2, 7))
    parser.add_argument("--output", required=True, type=Path)
    run(parser.parse_args())
