# Architecture & Technical Design

## 1. Modular Overview

The codebase is organized into cleanly separated ISO C11 modules with no global mutable state or static I/O toggles, allowing safe repeated calls in CLI, library, and test contexts.

| Module | Files | Responsibility |
| --- | --- | --- |
| Core Types | `include/types.h` | `Status` (`e_success` / `e_failure`) and `OperationType` enums |
| Shared Protocol & Utils | `include/common.h`, `src/common.c` | LSB bit pack/unpack (`uint8_t`, `uint32_t`), safe path/extension parsing, passcode validation, binary file sizing |
| BMP Subsystem | `include/bmp.h`, `src/bmp.c` | Endian-safe BMP header parser/validator, 4-byte scanline stride calculation, capacity computation, chunked header/tail copying, `-i` inspection |
| Encoder | `include/encode.h`, `src/encode.c` | Encode CLI validation, exact capacity checking, streaming chunked LSB embedding, automatic cleanup on failure |
| Decoder | `include/decode.h`, `src/decode.c` | Decode CLI validation, passcode/magic verification, bounds-checked extension & size parsing, streaming payload extraction |
| CLI Entrypoint | `src/main.c` | Command dispatch (`-e`, `-d`, `-i`, `-v`, `-h`) and usage output |

---

## 2. LSB Binary Wire Format

Every hidden payload is embedded into the **Least Significant Bit (bit 0)** of consecutive bytes inside the BMP raster pixel array, immediately starting at `pixel_offset` (typically byte 54 for standard `BITMAPINFOHEADER` images).

- **Bit order**: MSB-first (bit 7 down to bit 0 for bytes; bit 31 down to bit 0 for 32-bit unsigned integers).
- **Header preservation**: All bytes `[0, pixel_offset)` are copied verbatim without modification.
- **Tail preservation**: All pixel bytes after the encoded payload are copied verbatim in 4096-byte chunks.

| Order | Field | Raw Size (bytes) | Carrier Bytes Used | Notes |
| :---: | --- | ---: | ---: | --- |
| 1 | BMP Header | `pixel_offset` | Unmodified | Copied verbatim |
| 2 | Optional Passcode | `L_p` (`0..64`) | `8 * L_p` | Disallows `'*'` delimiter |
| 3 | Magic Delimiter | `1` (`'*'`) | `8` | Marks end of signature block |
| 4 | Extension Length | `4` (`uint32_t`) | `32` | Bounded to `0..16` |
| 5 | File Extension | `L_ext` (`0..16`) | `8 * L_ext` | e.g., `.txt`, `.c`, `.sh`, `.bin`, or empty |
| 6 | Secret File Size | `4` (`uint32_t`) | `32` | Exact payload byte length |
| 7 | Secret File Data | `N` | `8 * N` | Any text or binary file |
| 8 | Remaining Pixels | Remainder | Unmodified | Copied verbatim |

### Capacity Formula

Let $P$ be the validated BMP pixel data size in bytes:

$$P = \left\lfloor \frac{\text{width} \times (\text{bpp} / 8) + 3}{4} \right\rfloor \times 4 \times |\text{height}|$$

Required carrier bytes for a payload of $N$ bytes with passcode length $L_p$ and extension length $L_{\text{ext}}$:

$$C_{\text{req}} = 8 \times (L_p + 1 + 4 + L_{\text{ext}} + 4 + N) = 8 \times (L_p + L_{\text{ext}} + N + 9)$$

Maximum embeddable secret size:

$$N_{\max} = \max\!\left(0,\; \left\lfloor \frac{P}{8} \right\rfloor - (L_p + L_{\text{ext}} + 9)\right)$$

For `sample_data/beautiful.bmp` ($1024 \times 768$, 24-bit RGB):
- $P = 1024 \times 3 \times 768 = 2{,}359{,}296$ carrier bytes
- Total storable bytes = $294{,}912$ bytes
- For a `.txt` secret without passcode ($L_p = 0, L_{\text{ext}} = 4$): $N_{\max} = 294{,}899$ bytes ($\approx 287.99$ KB)

---

## 3. Pipeline Flowcharts

### Encoding Pipeline

```mermaid
flowchart TD
    A["CLI: -e cover.bmp secret [stego.bmp] [-p pass]"] --> B["Validate paths, extension & passcode"]
    B --> C["Open cover.bmp & secret (binary mode)"]
    C --> D["Parse & validate BMP header (BM, 24/32-bit, BI_RGB)"]
    D --> E["Verify secret non-empty & exact capacity check"]
    E --> F["Copy BMP header [0..pixel_offset)"]
    F --> G["Embed passcode + '*' magic delimiter"]
    G --> H["Embed 32-bit ext_len & extension bytes"]
    H --> I["Embed 32-bit file_size & stream payload (512 B chunks)"]
    I --> J["Stream remaining cover pixels (4096 B chunks)"]
    J --> K["Close handles & report success"]
```

### Decoding Pipeline

```mermaid
flowchart TD
    A["CLI: -d stego.bmp [output] [-p pass]"] --> B["Validate BMP path & optional passcode"]
    B --> C["Open stego.bmp & validate BMP header"]
    C --> D["Seek to pixel_offset"]
    D --> E["Decode & verify passcode + '*' delimiter"]
    E --> F["Decode ext_len (<= 16), extension & path-safety check"]
    F --> G["Decode 32-bit payload size & verify <= remaining carrier"]
    G --> H["Resolve output path & open output file (binary mode)"]
    H --> I["Stream decoded payload in 512 B chunks"]
    I --> J["Close handles & report success"]
```

---

## 4. Safety & Reliability Design

1. **Endian-Safe Header Parsing**: Reads BMP headers into raw `uint8_t[54]` buffers and unpacks little-endian fields explicitly without unaligned casts or compiler-specific struct packing.
2. **Strict BMP Validation**: Rejects non-`BM` files, compressed (`BI_RLE*`) images, palette-indexed (`<= 8` bpp) images, invalid dimensions, and truncated pixel arrays.
3. **Constant $O(1)$ Memory Footprint**: Zero VLAs (`-Wvla`); all encoding, decoding, and pixel copying stream through fixed stack buffers (`512`–`4096` bytes), avoiding stack overflow on large payloads or untrusted header offsets.
4. **Defensive Decoding**: Validates `extn_size <= MAX_FILE_SUFFIX`, rejects unsafe path characters (`/` `\` `..`, trailing dots, control bytes) in decoded extensions, rejects directory/invalid output targets, and validates `secret_file_size` fits inside the remaining BMP carrier bytes *before* creating the output file.
5. **In-Place Data-Loss Protection & Verified Cleanup**: Rejects same-file/aliased/symlink overwrite targets (`is_same_file_path`) and directory inputs before opening outputs, flushes and checks output streams (`fflush` / `ferror`) before reporting success, closes all `FILE *` handles centrally via `encode_info_close()` / `decode_info_close()`, and removes partially written output files if any error occurs mid-stream.
