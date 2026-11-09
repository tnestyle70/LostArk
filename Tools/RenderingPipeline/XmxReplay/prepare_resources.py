"""Create the upstream-generated C++ asset manifests from the pinned addon resource table."""
import argparse
import ast
import ctypes
import hashlib
import json
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--addon", type=Path, required=True)
parser.add_argument("--vendor", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
def sha(data):
    return hashlib.sha256(data).hexdigest()

source_root = args.vendor.resolve().parent.parent
source_hashes = json.loads(Path(__file__).with_name("source-sha256.json").read_text(encoding="utf-8"))
for relative, expected in source_hashes.items():
    data = (source_root / relative).read_bytes()
    if sha(data.replace(b"\r\n", b"\n")) != expected:
        raise ValueError(f"Modified upstream build input: {relative}")

pinned_addon = "05e83998d98b5fcc888aab6036a3ed37cc077857eb86b6544781921a959cea3a"
if sha(args.addon.read_bytes()) != pinned_addon:
    raise ValueError("Expected MFG Unlock 1.8.0 release addon")
k = ctypes.WinDLL("kernel32", use_last_error=True)
for name, inputs, result in [
    ("LoadLibraryExW", [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_ulong], ctypes.c_void_p),
    ("FindResourceW", [ctypes.c_void_p] * 3, ctypes.c_void_p),
    ("LoadResource", [ctypes.c_void_p] * 2, ctypes.c_void_p),
    ("SizeofResource", [ctypes.c_void_p] * 2, ctypes.c_ulong),
    ("LockResource", [ctypes.c_void_p], ctypes.c_void_p),
]:
    func = getattr(k, name)
    func.argtypes, func.restype = inputs, result
# LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE keeps addon entry points dormant.
module = k.LoadLibraryExW(str(args.addon.resolve()), None, 0x22)
if not module:
    raise ctypes.WinError(ctypes.get_last_error())
records = {}
for resource_id in range(7000, 7107):
    handle = k.FindResourceW(module, resource_id, 10)
    if handle:
        data = ctypes.string_at(k.LockResource(k.LoadResource(module, handle)), k.SizeofResource(module, handle))
        records[sha(data)] = resource_id, data
manifest = "d74bd783d29280ed372653701ce9b0395362e381faace1213206e0bdd9bfc9e5"
programs = [("programs/programs.tsv", manifest)]
for line in records[manifest][1].decode("ascii").splitlines():
    name, digest = line.split("\t")
    programs.append((f"programs/{name}.dxil", digest))

# Names and expected bytes belong to the same pinned release as xmx_generator.hpp.
tree = ast.parse((args.vendor / "generate_xess_shaders.py").read_text(encoding="utf-8"))
shader_list = next(node.value for node in tree.body if isinstance(node, ast.Assign)
                   and isinstance(node.targets[0], ast.Name) and node.targets[0].id == "SHADERS")
shaders = [(f"shaders/{ast.literal_eval(row.elts[0])}.dxil", ast.literal_eval(row.elts[-1])) for row in shader_list.elts]
if len(programs) != 55 or len(shaders) != 7:
    raise ValueError("Unexpected release manifest entry count")
args.output.mkdir(parents=True, exist_ok=True)
for group, label, entries in [("programs", "assets", programs), ("shaders", "shaders", shaders)]:
    code = ['#pragma once', '#include "runtime_payload.h"', 'namespace xess_payload::embedded {',
            f'inline constexpr Asset {label}[] = {{']
    for name, digest in entries:
        resource_id, data = records[digest]
        code.append(f'    {{{resource_id}, "{name}", "{digest}", {len(data)}}},')
    (args.output / f"embedded_xess_{group}.generated.h").write_text("\n".join(code + ["};", "}", ""]), encoding="utf-8")
print("Verified 54 DXIL programs, their manifest and seven replacement shaders.")
