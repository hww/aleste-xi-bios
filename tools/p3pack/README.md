# `p3pack` — Asset & Table Bank Compiler for Aleste LX (P3D Engine Rev 7)

`p3pack` is a zero-dependency C tool that compiles modular JSON asset manifests and indexed PNG graphics into self-describing 64 KB **Table Banks** (`.bnk`) ready for direct consumption by the Aleste LX Software GPU without runtime unpacking.

---

## 1. Key Features

* **Hierarchical Manifests:** A root scene manifest (`scene.json`) includes self-contained per-asset JSON files (`sprite`, `tilemap`, `text`). Paths inside asset manifests are resolved relative to the asset file itself, allowing asset folders to be moved or shared across levels.
* **Automatic Memory Layout:** Separates runtime-mutable tables (`VIEWPORTS`, `LAYERS`, `SPRITES`, `TEXT`) into the first 16 KB **Control Page** (`0x0000–0x3FFF`, enforcing the 16 KB limit) and places static data (`FRAMES`, `TILEMAP`, `FONT`, raw pixels) above `0x4000` (or into a separate `data_bank_id`).
* **Image-to-Tilemap Slicer (`mod_tilemap.c`):** Slices full-screen or level-sized PNG art into power-of-two tiles, reserves offset `0x0000` for empty transparent tiles, deduplicates identical tiles across `FLIP_X`, `FLIP_Y`, and `FLIP_X | FLIP_Y`, and automatically sets the `OPAQUE` tile flag when no index-`0` pixels are present.
* **Sprite Auto-Trimming (`mod_sprite.c`):** Crops transparent margins (`index == 0`) around sprite sheet frames and automatically recalculates trimmed `FrameDesc` pivot offsets (`ax`, `ay`).
* **1 bpp Font & Text Buffers (`mod_text.c`):** Packs 8×8 glyph sheets into 1 bpp bitmasks and pre-populates `TEXT` buffers with character/attribute words.
* **Incremental Builds (`.d` depfiles):** Emits Make-compatible `<output>.bnk.d` dependency files tracking every JSON and PNG touched during compilation.
* **Code Generation & Inspector:** Outputs C (`.h`) and Z80 assembly (`.inc`) symbol headers (`DIR_*`, `VP_*`, `LYR_*`), plus a built-in binary bank dumper (`--dump`).

---

## 2. Building & CLI Usage

### Build
From `tools/p3pack/`:

```bash
make          # builds ../../build/p3pack
make demo     # builds p3pack, generates sample PNGs, and packs demo/build/demo_scene.bnk
make dump     # runs p3pack --dump on the packed demo bank
```

### Command Line

```bash
p3pack <root_manifest.json>        # Compile a Table Bank (.bnk, .h, .inc, .bnk.d)
p3pack --dump <bank_file.bnk>      # Inspect header, directory entries, frames, and tilemap stats
```

---

## 3. Declarative JSON Format Reference

### 3.1. Root Scene Manifest (`scene.json`)

Defines the target bank ID, output paths, viewports, included asset manifests, and scene layers.

```json
{
  "bank_id": "0xFD",
  "data_bank_id": "0xFD",
  "out_bin": "build/demo_scene.bnk",
  "out_h": "build/demo_scene.h",
  "out_inc": "build/demo_scene.inc",

  "viewports": [
    {
      "name": "MAIN",
      "rect":,
      "bg_color": 1
    }
  ],

  "include": [
    "bg/bg.json",
    "ship/ship.json",
    "hud/hud.json"
  ],

  "layers": [
    {
      "name": "BG",
      "viewport": "MAIN",
      "map": "LEVEL_BG",
      "shader": "TILEMAP",
      "opaque": false,
      "wrap_x": true,
      "wrap_y": false
    }
  ]
}
```

#### Root Fields

| Field | Type | Required | Description |
| :--- | :--- | :--- | :--- |
| `bank_id` | string (hex/dec) | No | Physical 64 KB bank page ID (default `"0xFD"`). |
| `data_bank_id` | string (hex/dec) | No | Optional separate 64 KB bank for pixel data (defaults to `bank_id`). |
| `out_bin` | string | No | Output binary bank path (default `"build/bank.bnk"`). |
| `out_h` | string | No | Output C header with `#define` directory/viewport/layer indices. |
| `out_inc` | string | No | Output Z80 assembly include file with `EQU` constants. |
| `viewports` | array | No | List of `Viewport` definitions placed into Control Page (`DIR_VIEWPORTS`). |
| `include` | array of strings | No | Relative paths to local asset JSON manifests. |
| `layers` | array | No | List of `Layer` definitions placed into Control Page (`DIR_LAYERS`). Resolved after `include`. |

#### `viewports` Object

| Field | Type | Description |
| :--- | :--- | :--- |
| `name` | string | Symbolic name exported as `VP_<NAME>`. |
| `rect` | `[min_x, min_y, max_x, max_y]` | Hardware clipping bounds in screen pixels. |
| `bg_color` | int (0–255) | Palette index used by `SH_CLEAR`. |

#### `layers` Object

| Field | Type | Description |
| :--- | :--- | :--- |
| `name` | string | Symbolic name exported as `LYR_<NAME>`. |
| `viewport` | string | Name of a defined viewport (matches `VP_<viewport>`). |
| `map` | string | Name of a packed `tilemap` asset (matches `DIR_<map>`). |
| `shader` | string | `"TILEMAP"` (ID 16, default), `"BITMAP"` (ID 17), or `"FLOOR"` (ID 18). |
| `opaque` | bool | Sets `Layer.flags` bit 1 (`Opaque`). |
| `wrap_x` | bool | Sets `Layer.flags` bit 2 (`WrapX`). |
| `wrap_y` | bool | Sets `Layer.flags` bit 3 (`WrapY`). |

---

### 3.2. Asset Manifests (`include` targets)

Every included JSON file must contain a `"type"` field (`"tilemap"`, `"sprite"`, or `"text"`). All file paths inside an asset JSON are resolved relative to that JSON file's directory.

#### A. Tilemap (`"type": "tilemap"`)

Slices an indexed PNG image into `tile_w × tile_h` blocks, deduplicates tiles (including horizontal/vertical flips), and emits both the tileset pixel block and the `u16` tilemap array.

```json
{
  "type": "tilemap",
  "name": "LEVEL_BG",
  "source_image": "bg_art.png",
  "tile_w": 16,
  "tile_h": 16
}
```

| Field | Type | Description |
| :--- | :--- | :--- |
| `type` | `"tilemap"` | Asset type identifier. |
| `name` | string | Directory symbol exported as `DIR_<NAME>`. |
| `source_image` | string | Relative path to an 8-bit indexed PNG (`index 0` = transparent). |
| `tile_w`, `tile_h` | int | Tile dimensions in pixels. Must be powers of two with `tile_w * tile_h >= 16`. |

#### B. Sprite Sheet (`"type": "sprite"`)

Slices a uniform grid sprite sheet into frames, optionally trims transparent borders, builds a `FRAMES` table, and allocates runtime sprite slots in the Control Page.

```json
{
  "type": "sprite",
  "name": "PLAYER_SHIP",
  "file": "ship_sheet.png",
  "frame_w": 32,
  "frame_h": 32,
  "count": 4,
  "pivot_x": 16,
  "pivot_y": 16,
  "trim": true,
  "slots": 16
}
```

| Field | Type | Description |
| :--- | :--- | :--- |
| `type` | `"sprite"` | Asset type identifier. |
| `name` | string | Exports `DIR_<NAME>` (SPRITES table) and `DIR_<NAME>_FRAMES` (FRAMES table). |
| `file` | string | Relative path to an 8-bit indexed PNG sprite sheet (`index 0` = transparent). |
| `frame_w`, `frame_h` | int | Grid cell size per frame in pixels. |
| `count` | int | Number of frames to extract (left-to-right, top-to-bottom). Frame `0` is reserved as null. |
| `pivot_x`, `pivot_y` | int | Logical anchor offset inside the untrimmed `frame_w × frame_h` cell. |
| `trim` | bool | If `true`, crops transparent margins and adjusts `FrameDesc.ax` / `ay`. |
| `slots` | int | Number of 8-byte `Sprite` runtime slots to allocate in the Control Page. |

#### C. Text & 1 bpp Font (`"type": "text"`)

Converts an 8×8 glyph sheet into a 1 bpp `FONT` table and allocates a 2-byte-per-cell `TEXT` buffer in the Control Page.

```json
{
  "type": "text",
  "name": "HUD_BAR",
  "font_file": "font8x8.png",
  "glyph_count": 64,
  "first_char": 32,
  "cols": 24,
  "rows": 1,
  "initial": "ALESTE LX  SCORE 001200"
}
```

| Field | Type | Description |
| :--- | :--- | :--- |
| `type` | `"text"` | Asset type identifier. |
| `name` | string | Exports `DIR_<NAME>` (TEXT table) and `DIR_<NAME>_FONT` (FONT table). |
| `font_file` | string | Relative path to PNG glyph grid (8×8 cells; non-zero pixels become `1` bits). |
| `glyph_count` | int | Total number of glyphs to pack. |
| `first_char` | int | ASCII code of the first glyph (e.g. `32` for `' '`). |
| `cols`, `rows` | int | Dimensions of the text buffer in character cells. |
| `initial` | string | Optional initial string written into the text buffer (default attribute `0xF0`). |

---

## 4. Known Limitations & Planned Extensions (Draft Status)

* **Separate Data Bank Output:** While `data_bank_id` allocates offsets in `ctx.data_mem`, writing a second `.bnk` file for `data_mem` is not yet wired in `main.c`.
* **Tilemap Modes:** Currently supports image-to-tilemap slicing; external map imports (e.g., Tiled `.csv` + explicit tileset) and `PRIO` pass bit assignment are planned next.
* **Additional Modules:** `BITMAP`, `SHIFTS`, `REMAP`, `PALETTE`, and `SHADERS` pack modules follow the `mod_*.c` pattern in `p3pack.h` and can be added incrementally.
