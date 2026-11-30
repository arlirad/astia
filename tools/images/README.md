# Banner image assets

`img/banner.png` and `frontend/public/img/banner.png` are the committed banner
assets used by the README and portal. They are byte-identical: the root copy is
consumed by GitHub, and the frontend copy is served by Angular.

`astia_banner_assets` (registered in the root `CMakeLists.txt`) validates the
committed files with `png_asset.py` and `banner-assets.json`, using the Python
standard library only: PNG structure and CRCs, exact 3072x1024 canvas, 96 DPI
`pHYs`, byte-identical copies, decoded pixels pinned by manifest, and raster
references from the README and portal. It does not invoke Inkscape or require
the custom font, so it is safe for normal builds and CI.

## Structural validation

`read_png_info()` enforces the following chunk grammar. Every violation raises
`ValueError` with a message naming the rule.

| Rule | Enforced |
| --- | --- |
| PNG signature, 8-byte chunk headers, chunk lengths fit the stream, chunk CRCs | yes |
| `IHDR` first, exactly once, 13-byte payload, compression/filter method 0 | yes |
| `IEND` last, exactly once, empty payload; no chunks after `IEND` | yes |
| Unknown critical chunks rejected; unknown ancillary chunks ignored | yes |
| `IDAT` chunks consecutive | yes |
| `PLTE` at most once and before the first `IDAT` | yes |
| `PLTE` forbidden for greyscale colour types 0 and 4 | yes |
| `PLTE` length is 3..768 bytes and a multiple of 3 | yes |
| Indexed colour type 3 requires `PLTE` | yes |
| `tRNS` at most once and before the first `IDAT` | yes |
| `tRNS` follows `PLTE` when a palette is present | yes |
| `tRNS` forbidden for alpha colour types 4 and 6 | yes |
| `tRNS` length is 2 bytes (type 0), 6 bytes (type 2), or 1..palette entries (type 3) | yes |
| `pHYs` length 9; `tEXt`/`zTXt`/`iTXt`/`iCCP` payload structure | yes |
| Palette entry count against indexed bit depth | no |
| `tRNS` sample values against bit depth | no |
| Ancillary chunk ordering other than `tRNS` (for example `pHYs` before `IDAT`) | no |
| Reserved-bit and safe-to-copy semantics of chunk names | no |

`decode_rgba()` additionally requires 8-bit, non-interlaced RGBA image data with
an exact inflate length.

## Regeneration (maintainers only)

`render_banner.py` is a maintainer tool, not a build or test dependency. It is
never invoked by CMake, CTest, the frontend prebuild/pretest hooks, or CI. It
requires:

- Inkscape 1.4.4
- ArliradFlash Regular with SHA-256
  `f72b16467d5334a5e62c4a83d066ccd86cbc5ae5163925ed5f1e11f7eb75094c`
- fontconfig (`fc-match`)

Run from the repository root:

```sh
python3 tools/images/render_banner.py
```

The script verifies the renderer and font, renders `img/banner.svg` twice,
drops nondeterministic metadata, writes both PNGs, and fails closed if the
renders differ or the pinned inputs are unavailable.
