"""Makes reference vectors with the ORIGINAL code of hass-ble-esl and gicisky-tag.

Reads the input images made by gen-atc1441.mjs (run it first) and writes, in testdata/vectors:
  - hass-0033-planes.bin, hass-0033-lines.bin and hass-010B-planes.bin
  - gicisky-250x122.bin
  - hass-xte-psj213[-bands|-bwry]-pixels.bin, -object.bin and -blocks.bin (the Poshiji XTE protocol; hass-ble-esl
    6a4db85)

Use (at the repository root, with the sources in references/ and the virtual environment made as the README
explains):
  tools/vectors/.venv/Scripts/python.exe -I tools/vectors/gen-references.py [xte]
"""

import importlib
import sys
import types
from pathlib import Path
from types import SimpleNamespace

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
REFS = ROOT / "references"
OUT = ROOT / "testdata" / "vectors"


def load_rgb(name: str, width: int, height: int) -> Image.Image:
    data = (OUT / name).read_bytes()
    return Image.frombytes("RGBA", (width, height), data).convert("RGB")


def hass_image_module():
    """Imports picksmart/image.py without running the package's __init__.py, which needs Home Assistant."""
    package_dir = REFS / "hass-ble-esl" / "custom_components" / "ble_esl" / "esl_ble" / "picksmart"
    package = types.ModuleType("picksmart")
    package.__path__ = [str(package_dir)]
    sys.modules["picksmart"] = package
    return importlib.import_module("picksmart.image")


def hass_vectors() -> None:
    image = hass_image_module()
    # Parameters copied from devices.py (models 0x0033 and 0x010B).
    cases = [
        ("hass-0033-planes.bin", "input-296x128.rgba", 296, 128,
         {"rotation": 90, "mirror_x": False, "mirror_y": False, "encoding": "planes"}),
        ("hass-0033-lines.bin", "input-296x128.rgba", 296, 128,
         {"rotation": 90, "mirror_x": False, "mirror_y": False, "encoding": "lines"}),
        ("hass-010B-planes.bin", "input-250x128.rgba", 250, 128,
         {"rotation": 270, "mirror_x": True, "mirror_y": False, "encoding": "planes"}),
    ]
    for out_name, in_name, width, height, extra in cases:
        preset = SimpleNamespace(width=width, height=height, colors="BWR", extra=extra)
        payload = image.encode_image(load_rgb(in_name, width, height), preset)
        (OUT / out_name).write_bytes(payload)
        print(f"{out_name}: {len(payload)} bytes")


def gicisky_vectors() -> None:
    sys.path.insert(0, str(REFS / "gicisky-tag"))
    from gicisky_tag.encoder import Dither, encode_image

    payload = encode_image(load_rgb("input-250x122.rgba", 250, 122), dithering=Dither.NONE)
    (OUT / "gicisky-250x122.bin").write_bytes(bytes(payload))
    print(f"gicisky-250x122.bin: {len(payload)} bytes")


def hass_xte_modules():
    """Imports xte/image.py and xte/wire.py without the package's __init__.py (Home Assistant, bleak).

    wire.py takes DeviceError from blesession, a Bluetooth helper package: a stand-in class is enough here.
    """
    blesession = types.ModuleType("blesession")
    blesession.DeviceError = type("DeviceError", (Exception,), {})
    sys.modules.setdefault("blesession", blesession)
    package_dir = REFS / "hass-ble-esl" / "custom_components" / "ble_esl" / "esl_ble" / "xte"
    package = types.ModuleType("xte")
    package.__path__ = [str(package_dir)]
    sys.modules["xte"] = package
    return importlib.import_module("xte.image"), importlib.import_module("xte.wire")


def to_bwr(image: Image.Image) -> Image.Image:
    """Our reduction to pure colours (docs/design.md §6.6, atc1441's thresholds): red when R > 170 and G < 170,
    else white when the luminance is above 128, else black. hass-ble-esl's own quantizer picks the nearest of four
    colours (yellow too), which differs on the test image's in-between colours; given pure colours, it keeps them."""
    raw = image.convert("RGB").tobytes()
    out = bytearray()
    for i in range(0, len(raw), 3):
        r, g, b = raw[i], raw[i + 1], raw[i + 2]
        if r > 170 and g < 170:
            out += b"\xff\x00\x00"
        elif 0.2126 * r + 0.7152 * g + 0.0722 * b > 128:
            out += b"\xff\xff\xff"
        else:
            out += b"\x00\x00\x00"
    return Image.frombytes("RGB", image.size, bytes(out))


def bands_250x122() -> Image.Image:
    """Large areas of one colour (long runs, runs across the half of the frame), the same image in the C# and C++
    tests (XteVectors.Bands): white; black 10..119 x 10..59; red 130..239 x 20..109; a black row at y = 100."""
    image = Image.new("RGB", (250, 122), (255, 255, 255))
    for x in range(250):
        for y in range(122):
            if 10 <= x < 120 and 10 <= y < 60:
                image.putpixel((x, y), (0, 0, 0))
            elif 130 <= x < 240 and 20 <= y < 110:
                image.putpixel((x, y), (255, 0, 0))
            elif y == 100:
                image.putpixel((x, y), (0, 0, 0))
    return image


def bands_bwry_250x122() -> Image.Image:
    """The bands with yellow, all four colours (XteVectors.BandsBwry in the C# tests, xteBandsBwry in the C++ ones):
    the bands, then yellow 10..119 x 66..95 and a yellow row at y = 112."""
    image = bands_250x122()
    for x in range(250):
        for y in range(122):
            if (10 <= x < 120 and 66 <= y < 96) or y == 112:
                image.putpixel((x, y), (255, 255, 0))
    return image


def hass_xte_vectors() -> None:
    image, wire = hass_xte_modules()
    # Parameters copied from xte/devices.py (PSJ-213, device number 140).
    preset = SimpleNamespace(key="psj-213", width=250, height=122, colors="BWRY",
                             extra={"device_number": 140, "rotation": 90})
    for stem, drawing in (("hass-xte-psj213", to_bwr(load_rgb("input-250x122.rgba", 250, 122))),
                          ("hass-xte-psj213-bands", bands_250x122()),
                          ("hass-xte-psj213-bwry", bands_bwry_250x122())):
        packed = image.encode_image(drawing, preset)
        obj = wire.image_object(packed, *image.buffer_size(preset))
        blocks = wire.blocks(obj)
        for suffix, data in (("pixels", packed), ("object", obj), ("blocks", b"".join(blocks))):
            (OUT / f"{stem}-{suffix}.bin").write_bytes(data)
            print(f"{stem}-{suffix}.bin: {len(data)} bytes")
        start = wire.command(bytes((1,)) + len(obj).to_bytes(4, "big"))
        print(f"  {len(blocks)} blocks; start command {start.hex()}")


if __name__ == "__main__":
    # No argument: every vector. "xte": only the XTE (Poshiji) ones, which need only hass-ble-esl.
    if sys.argv[1:] == ["xte"]:
        hass_xte_vectors()
    else:
        hass_vectors()
        gicisky_vectors()
        hass_xte_vectors()
