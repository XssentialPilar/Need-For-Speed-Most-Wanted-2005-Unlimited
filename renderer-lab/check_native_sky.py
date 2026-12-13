"""Verify three complete headless runs, including the factory trace and GPU pixels."""
import argparse
from pathlib import Path
import re
import struct
import subprocess

APIS = {"d3d12": "d3d12!D3D12CreateDevice", "d3d11": "d3d11!D3D11CreateDevice",
        "vulkan": "vulkan_1!vkCreateDevice"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def run(stage, api):
    output = subprocess.run([str(stage / "RockportNativeTest.exe"), api, "--sky", "--headless"],
                            cwd=stage, stdout=subprocess.PIPE, text=True, check=True).stdout
    print(output, end="")
    return Path(next(line[6:] for line in output.splitlines() if line.startswith("Logs: ")))


def read_run(folder, api):
    factory = (folder / "factories.log").read_text(errors="replace")
    entries = re.findall(r"Factory entry: ([^,]+),", factory)
    require(entries and all(name.startswith(APIS[api]) for name in entries) and
            "Game exit=0, selected API entry observed=1" in factory, f"{api} factory test failed")
    log = (folder / "NFSMW-graphics.log").read_text(errors="replace")
    for token in ("headless", "FE readback", "VP6 frame", "effect=19 triangles=160",
                  "Sky readback: 1 indexed draw", "sky verification completed (exit=0)"):
        require(token in log, f"{api} missing {token}")
    if api == "d3d12":
        diagnostics = re.findall(r"D3D12 validation: (\d+) warnings, (\d+) errors", log)
        require(diagnostics and set(diagnostics) == {("0", "0")}, "D3D12 validation failed")
    params = re.findall(r"^Sky (?:matrix|atmosphere|eye|weather|view 1): .+$", log, re.M)
    require(len(params) == 12, f"{api} incomplete sky parameters")
    bmp = (folder / "native-sky.bmp").read_bytes()
    offset, header, w, h, planes, bits, compression = struct.unpack_from("<IIiiHHI", bmp, 10)
    require(bmp[:2] == b"BM" and (offset, header, planes, bits, compression) == (54, 40, 1, 32, 0)
            and w > 0 and h < 0 and len(bmp) == offset - 4*w*h, f"{api} invalid capture")
    pixels = bmp[offset:]
    require(any(max(pixels[c::4]) != min(pixels[c::4]) for c in range(3)), f"{api} uniform image")
    print(f"{api} {folder.name} {w} x {-h} OK")
    return (params, w, h), pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--existing", nargs=3, metavar=("DX12", "DX11", "VULKAN"))
    args = parser.parse_args()
    stage = args.stage.resolve()
    reference = None
    for i, api in enumerate(APIS):
        folder = stage / args.existing[i] if args.existing else run(stage, api)
        metadata, pixels = read_run(folder, api)
        if reference is None:
            reference = metadata, pixels
            continue
        require(metadata == reference[0], f"{api} different camera, atmosphere or dimensions")
        other = reference[1]
        changed = maximum = 0
        for j in range(0, len(other), 4):
            if pixels[j:j+3] != other[j:j+3]:
                changed += 1
                maximum = max(maximum, *(abs(pixels[j+c]-other[j+c]) for c in range(3)))
        print(f"{api} vs d3d12: {changed}/{len(other)//4} pixels differ, maximum RGB delta {maximum}/255")
        require(maximum <= 2, f"{api} image mismatch")


if __name__ == "__main__":
    main()
