"""Evaluate two recorded pre-HUD LostArk frames with NVIDIA NGX on a separate D3D12 device."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image

from replay_temporal_pair import prepare_capture


def file_hash(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def camera_cut(directory):
    # CLiveFrameInputs의 카메라 이력 경계와 맞춘다. 구형 캡처에는 두 draw 사이의 실측 시간이 없다.
    frames = [json.loads((directory / f"{i}.json").read_text(encoding="utf-8")) for i in range(2)]
    previous, current = [np.linalg.inv(np.asarray(f["view"]).reshape(4, 4)) for f in frames]
    focal = [f["projection"][5] for f in frames]
    movement = np.square(current[3, :3] - previous[3, :3]).sum()
    return bool(movement > 25 or (current[2, :3] @ previous[2, :3]) < .7071
                or (current[1, :3] @ previous[1, :3]) < .7071 or focal[0] == 0
                or not (.8 <= focal[1] / focal[0] <= 1.25))


def run(args):
    output = args.output.resolve()
    if output.exists():
        raise FileExistsError("Choose a new output directory")
    provider = args.provider.resolve(strict=True)
    settings = json.loads((provider.parent / "provider.json").read_text(encoding="utf-8"))
    feature_dir = Path(settings["featureDirectory"]).resolve(strict=True)
    if (file_hash(provider) != settings["executableSha256"]
            or file_hash(feature_dir / "nvngx_dlss.dll") != settings["featureSha256"]):
        raise ValueError("Provider or NVIDIA feature hash differs from the recorded build")
    output.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(dir=output.parent, prefix=output.name + ".partial-"))
    try:
        with tempfile.TemporaryDirectory(dir=stage) as temp:
            pack = Path(temp)
            meta = prepare_capture(args.capture, pack)
            width, height = meta["width"], meta["height"]
            cut = camera_cut(args.capture)
            (pack / "history.txt").write_text(f"{int(cut)}\n", encoding="ascii")
            if cut:
                np.zeros((height, width, 2), dtype="<f2").tofile(pack / "1.rg16")
            for i in range(2):
                depth = np.memmap(pack / f"{i}.r32", dtype="<f4", mode="r", shape=(height, width))
                valid_depth = np.isfinite(depth).all() and np.min(depth) >= 0 and np.max(depth) <= 1
                del depth
                if not valid_depth:
                    raise ValueError("Captured hardware depth must be finite D3D NDC in [0, 1]")
                raw = (pack / f"{i}.rgba").read_bytes()
                Image.frombytes("RGBA", (width, height), raw).save(stage / f"{i}-input.png")
            with (stage / "ngx.log").open("wb") as log:
                subprocess.run([str(provider), args.mode, str(feature_dir), str(pack), str(stage)],
                               stdout=log, stderr=subprocess.STDOUT, check=True, timeout=240)
        optimal_w, optimal_h, out_w, out_h = map(int, (stage / "dimensions.txt").read_text(encoding="ascii").split())
        expected = (width, height) if args.mode == "dlaa" else (width + (width + 1) // 2, height + (height + 1) // 2)
        if (out_w, out_h) != expected or not (optimal_w and optimal_h):
            raise ValueError("Unexpected evaluated output extent")
        hashes = []
        for i in range(2):
            image = stage / f"{i}.rgba16f"
            if image.stat().st_size != out_w * out_h * 8:
                raise ValueError("Incomplete GPU readback")
            pixels = np.memmap(image, dtype="<f2", mode="r", shape=(out_h, out_w, 4))
            rgb = pixels[:, :, :3]
            try:
                if not np.isfinite(rgb).all():
                    raise ValueError("Non-finite RGB from NGX")
                # 출력은 SDR 표시 수치다. alpha 채널을 사용하지 않고 PNG에서 양자화한다.
                png = np.rint(np.clip(rgb.astype(np.float32), 0, 1) * 255).astype(np.uint8)
                Image.fromarray(png).save(stage / f"{i}-{args.mode}.png")
            finally:
                del rgb, pixels
            hashes.append(file_hash(image))
        meta.update(mode=args.mode, source=str(args.capture.resolve()), evaluatedFrames=2,
                    inputSize=[width, height], outputSize=[out_w, out_h], vendorOptimalInput=[optimal_w, optimal_h],
                    jitterPixels=[[0, 0], [0, 0]], reset=[True, cut],
                    color="Normalized captured SDR code values in FP16; pre-HUD, after world tonemapping.",
                    featureSha256=settings["featureSha256"], providerSha256=settings["executableSha256"],
                    outputFp16Sha256=hashes, evaluator="NVSDK_NGX_D3D12_EvaluateFeature",
                    scope="Two recorded frames, estimated motion, no projection jitter, no swap chain or world runtime override.")
        (stage / "replay.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
        stage.rename(output)
        print(output)
    except Exception as error:
        (stage / "failure.txt").write_text(str(error), encoding="utf-8")
        failed = output.with_name(output.name + ".failed")
        if not failed.exists():
            stage.rename(failed)
        raise


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("capture", type=Path)
    cli.add_argument("--provider", type=Path, required=True, help="Built NgxCaptureReplay.exe")
    cli.add_argument("--mode", choices=("dlaa", "quality"), required=True)
    cli.add_argument("--output", type=Path, required=True, help="New output folder")
    run(cli.parse_args())
