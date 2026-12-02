"""Gera vetores de referência com o código ORIGINAL do hass-ble-esl e do gicisky-tag.

Lê as imagens de entrada criadas por gerar-atc1441.mjs (corra esse primeiro) e grava:
  - hass-0033-planes.bin, hass-0033-lines.bin e hass-010B-planes.bin
  - gicisky-250x122.bin

Uso (na raiz do projeto, com o ambiente virtual criado como explica o README):
  tools/vetores/.venv/Scripts/python.exe -I tools/vetores/gerar-referencias.py
"""

import importlib
import sys
import types
from pathlib import Path
from types import SimpleNamespace

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
REFS = ROOT / "referencias"
OUT = ROOT / "tests" / "Etiquetas.Tests" / "Vetores"


def load_rgb(name: str, width: int, height: int) -> Image.Image:
    data = (OUT / name).read_bytes()
    return Image.frombytes("RGBA", (width, height), data).convert("RGB")


def hass_image_module():
    """Importa picksmart/image.py sem correr o __init__.py do pacote, que precisa do Home Assistant."""
    package_dir = REFS / "hass-ble-esl" / "custom_components" / "ble_esl" / "esl_ble" / "picksmart"
    package = types.ModuleType("picksmart")
    package.__path__ = [str(package_dir)]
    sys.modules["picksmart"] = package
    return importlib.import_module("picksmart.image")


def hass_vectors() -> None:
    image = hass_image_module()
    # Parâmetros copiados de devices.py (modelos 0x0033 e 0x010B).
    cases = [
        ("hass-0033-planes.bin", "entrada-296x128.rgba", 296, 128,
         {"rotation": 90, "mirror_x": False, "mirror_y": False, "encoding": "planes"}),
        ("hass-0033-lines.bin", "entrada-296x128.rgba", 296, 128,
         {"rotation": 90, "mirror_x": False, "mirror_y": False, "encoding": "lines"}),
        ("hass-010B-planes.bin", "entrada-250x128.rgba", 250, 128,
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

    payload = encode_image(load_rgb("entrada-250x122.rgba", 250, 122), dithering=Dither.NONE)
    (OUT / "gicisky-250x122.bin").write_bytes(bytes(payload))
    print(f"gicisky-250x122.bin: {len(payload)} bytes")


if __name__ == "__main__":
    hass_vectors()
    gicisky_vectors()
