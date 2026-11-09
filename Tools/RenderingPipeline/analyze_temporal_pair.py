"""Analyze a Debug Display Preview frame-pair capture. Requires numpy and opencv-python."""

import argparse
import json
from pathlib import Path
import struct
import tempfile

import cv2
import numpy as np


def load_dds(path, width, height, depth):
    """DirectXTK writes either legacy DDS pixel formats or the equivalent DX10 header."""
    with path.open("rb") as stream:
        header = stream.read(128)
        if len(header) != 128 or header[:4] != b"DDS ":
            raise ValueError(f"Invalid DDS header: {path}")
        word = lambda offset: struct.unpack_from("<I", header, offset)[0]
        if (word(4), word(12), word(16), word(76)) != (124, height, width, 32):
            raise ValueError(f"Unexpected DDS dimensions or header: {path}")
        fourcc = header[84:88]
        if fourcc == b"DX10":
            ext = stream.read(20)
            if len(ext) != 20 or struct.unpack("<5I", ext)[:4] != (2 if depth else 28, 3, 0, 1):
                raise ValueError(f"Unexpected DXGI format, resource dimension or array size: {path}")
        elif depth:
            if word(84) != 116:  # D3DFMT_A32B32G32R32F
                raise ValueError(f"Expected RGBA32_FLOAT: {path}")
        elif word(88) != 32 or tuple(word(i) for i in (92, 96, 100, 104)) != (255, 65280, 16711680, 4278190080):
            raise ValueError(f"Expected little-endian RGBA8: {path}")
        offset = stream.tell()
    dtype = np.dtype("<f4" if depth else "u1")
    if path.stat().st_size != offset + width * height * 4 * dtype.itemsize:
        raise ValueError(f"Unexpected DDS length: {path}")
    return np.memmap(path, mode="r", dtype=dtype, offset=offset, shape=(height, width, 4))


def load_frame(directory, index):
    meta = json.loads((directory / f"{index}.json").read_text(encoding="utf-8"))
    width, height = meta["width"], meta["height"]
    if not (isinstance(width, int) and isinstance(height, int) and 1 <= width <= 16384 and 1 <= height <= 16384):
        raise ValueError("Invalid D3D11 frame extent")
    view = np.asarray(meta["view"], dtype=np.float64).reshape(4, 4)
    proj = np.asarray(meta["projection"], dtype=np.float64).reshape(4, 4)
    if not np.isfinite(view).all() or not np.isfinite(proj).all() or meta["jitterPixels"] != [0, 0]:
        raise ValueError("Expected finite unjittered world camera matrices")
    hdr_depth = load_dds(directory / f"{index}-depth.dds", width, height, True)
    color = load_dds(directory / f"{index}-color.dds", width, height, False)
    return meta, view @ proj, hdr_depth[:, :, 0], cv2.cvtColor(color, cv2.COLOR_RGBA2GRAY)


def reproject(current_depth, previous_depth, clip_to_previous):
    """Return bilaterally visible camera reprojection at each current pixel, in render pixels."""
    h, w = current_depth.shape
    dx = np.arange(w, dtype=np.float64)[None, :] + 0.5
    vectors = np.zeros((h, w, 2), dtype=np.float32)
    valid = np.zeros((h, w), dtype=bool)
    # 4K 캡처의 여러 배에 달하는 Nx4 float64 행렬을 한꺼번에 만들지 않는다.
    for start in range(0, h, 64):
        rows = slice(start, min(start + 64, h))
        dy = np.arange(start, rows.stop, dtype=np.float64)[:, None] + 0.5
        z = current_depth[rows]
        clip = np.empty((*z.shape, 4), dtype=np.float64)
        clip[:, :, 0], clip[:, :, 1] = 2.0 * dx / w - 1.0, 1.0 - 2.0 * dy / h
        clip[:, :, 2], clip[:, :, 3] = z, 1
        prev = clip @ clip_to_previous
        visible = np.isfinite(prev).all(axis=2) & (prev[:, :, 3] > 1e-7) & (z >= 0) & (z < 1)
        prev[:, :, :3] /= np.where(visible, prev[:, :, 3], 1)[:, :, None]
        px = (prev[:, :, 0] + 1) * (w * 0.5)
        py = (1 - prev[:, :, 1]) * (h * 0.5)
        visible &= (px >= 0) & (px < w) & (py >= 0) & (py < h)
        ix = np.where(visible, px, 0).astype(np.intp)
        iy = np.where(visible, py, 0).astype(np.intp)
        # NDC 깊이 차이로 가려진 표면을 제외하는 근사다. 같은 깊이의 움직이는 물체는 구별되지 않는다.
        visible &= np.abs(previous_depth[iy, ix] - prev[:, :, 2]) <= 0.001
        vectors[rows, :, 0] = np.where(visible, px - dx, 0)
        vectors[rows, :, 1] = np.where(visible, py - dy, 0)
        valid[rows] = visible
    return vectors, valid


def estimate_image_motion(current, previous):
    """Estimate total image flow (including moving foreground), with a round-trip check."""
    def flow(a, b):
        return cv2.calcOpticalFlowFarneback(a, b, None, .5, 4, 21, 5, 7, 1.5, 0)

    backward, forward = flow(current, previous), flow(previous, current)
    h, w = current.shape
    x = backward[:, :, 0] + np.arange(w, dtype=np.float32)[None, :]
    y = backward[:, :, 1] + np.arange(h, dtype=np.float32)[:, None]
    reverse = cv2.remap(forward, x, y, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    consistent = np.linalg.norm(backward + reverse, axis=2) <= 1
    textured = cv2.cornerMinEigenVal(current, blockSize=5) > 1e-5
    return backward, consistent & textured & (x >= 0) & (x <= w - 1) & (y >= 0) & (y <= h - 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, help="temporal_* capture directory")
    parser.add_argument("--output", type=Path, help="Output NPZ (default: motion.npz next to the DDS files)")
    args = parser.parse_args()
    previous, prev_matrix, prev_z, prev_img = load_frame(args.capture, 0)
    current, cur_matrix, cur_z, cur_img = load_frame(args.capture, 1)
    if (current["frameId"] != previous["frameId"] + 1 or current["level"] != previous["level"]
            or prev_z.shape != cur_z.shape):
        raise ValueError("Frames must be consecutive and share a level and extent")
    camera, depth_valid = reproject(cur_z, prev_z, np.linalg.solve(cur_matrix, prev_matrix))
    image, flow_valid = estimate_image_motion(cur_img, prev_img)
    # flow-camera 는 영상 좌표에서 보인 잔차다. per-object 월드 행렬이나 이전 스키닝에서 얻은 속도가 아니다.
    residual_valid = depth_valid & flow_valid
    residual = image - camera
    residual[~residual_valid] = 0
    target = args.output or args.capture / "motion.npz"
    if target.exists() or target.suffix.lower() != ".npz":
        raise ValueError(f"Choose a new .npz output path: {target}")
    metadata = {
        "currentFrame": current["frameId"], "previousFrame": previous["frameId"],
        "units": "current pixel to previous pixel; +x right, +y down",
        "camera": "static-world reprojection; valid where previous NDC depth agrees within 0.001",
        "image": "Farneback optical flow; confidence requires local texture and <=1px round-trip",
        "residual": "image minus camera on shared valid support; includes real motion and estimation error",
    }
    with tempfile.NamedTemporaryFile(dir=target.parent, suffix=".npz", delete=False) as tmp:
        staged = Path(tmp.name)
    try:
        np.savez_compressed(staged, camera_pixels=camera, camera_valid=depth_valid,
                            image_pixels=image, image_valid=flow_valid, residual_pixels=residual,
                            residual_valid=residual_valid, metadata=json.dumps(metadata))
        # Windows rename 거절로 동시 실행이 먼저 쓴 파일을 보존한다.
        staged.rename(target)
    finally:
        staged.unlink(missing_ok=True)
    print(f"{target} | camera valid {depth_valid.mean():.1%}, image valid {flow_valid.mean():.1%}")


if __name__ == "__main__":
    main()
