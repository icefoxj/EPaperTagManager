# stb (vendored)

`stb_image.h` (v2.34) and `stb_image_write.h` (v1.19) by Sean Barrett, public domain or MIT (see `LICENSE`),
copied unchanged from https://github.com/nothings/stb at commit `6b5799bae8a1fe3792691ef4b72ae26434c3e799`
(master, 2026-12-02).

| File | SHA-256 |
| --- | --- |
| `stb_image.h` | `dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020` |
| `stb_image_write.h` | `5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b` |
| `LICENSE` | `eb36e45c704dd0b59730115523e089b051852625b4db0a6fe76c991900af20e7` |

Only `src/imageio.cpp` includes them, so the rest of the library builds without them (`EPTAG_NO_STB`).
