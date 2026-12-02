"""Makes reference vectors with the ORIGINAL code of hass-ble-esl and gicisky-tag.

Reads the input images made by gen-atc1441.mjs (run it first) and writes, in testdata/vectors:
  - hass-0033-planes.bin, hass-0033-lines.bin and hass-010B-planes.bin
  - gicisky-250x122.bin

Use (at the repository root, with the sources in references/ and the virtual environment made as the README
explains):
  tools/vectors/.venv/Scripts/python.exe -I tools/vectors/gen-references.py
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


if __name__ == "__main__":
    hass_vectors()
    gicisky_vectors()
