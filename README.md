# LSB Image Steganography (ISO C11)

[![CI](https://github.com/antonyjose681/lsb-image-steganography/actions/workflows/ci.yml/badge.svg)](https://github.com/antonyjose681/lsb-image-steganography/actions/workflows/ci.yml)
[![C11](https://img.shields.io/badge/standard-ISO%20C11-blue.svg)](https://en.cppreference.com/w/c/11)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

A modular, strict ISO C11 command-line tool for hiding arbitrary text or binary files inside uncompressed 24-bit and 32-bit BMP images using **Least Significant Bit (LSB)** steganography, with optional passcode protection, BMP capacity inspection, and zero-overhead streaming I/O.

---

## Key Features

- **Imperceptible LSB Embedding**: Modifies only the least significant bit (bit 0) of each pixel channel byte, keeping changes visually indistinguishable while preserving the original BMP header intact.
- **Any File Type (Text & Binary)**: Embeds `.txt`, `.c`, `.sh`, `.json`, extensionless files, or arbitrary binary files cleanly using binary-safe I/O (`"rb"` / `"wb"`).
- **Optional Passcode Protection (`-p`)**: Embeds a user-defined passcode signature terminated by a magic delimiter (`*`) and rejects unauthorized or mismatched decode attempts.
- **BMP Inspection Mode (`-i`)**: Parses BMP headers and reports image dimensions, scanline orientation, color depth, pixel byte count, and exact maximum secret payload capacity.
- **Streaming $O(1)$ Memory Engine**: Processes large payloads and cover images in fixed-size chunks with zero VLAs (`-Wvla`) and zero dynamic memory leaks.
- **Defensive Validation**: Validates BMP signatures, compression (`BI_RGB`), color depth (`24`/`32`-bit), scanline padding, exact capacity limits, same-file/symlink overwrite protection, directory path rejection, decoded extension path safety, output flush checks, and payload bounds before writing output files.
- **Automated Quality Gates**: Strict `-std=c11 -Wall -Wextra -Werror -pedantic -Wshadow -Wvla` build, C unit tests, end-to-end Bash CLI tests, AddressSanitizer + UndefinedBehaviorSanitizer checks, and cross-platform GitHub Actions CI (Linux `gcc`/`clang`, macOS `clang`, Windows MinGW64 `gcc`).

---

## Project Structure

```text
.
├── .editorconfig
├── .gitattributes
├── .github/
│   ├── ISSUE_TEMPLATE/
│   │   ├── bug_report.md
│   │   └── feature_request.md
│   ├── PULL_REQUEST_TEMPLATE.md
│   └── workflows/
│       └── ci.yml           # Cross-platform CI (Linux, macOS, Windows + ASan/UBSan)
├── .gitignore
├── CONTRIBUTING.md
├── LICENSE
├── Makefile
├── README.md
├── SECURITY.md
├── docs/
│   └── ARCHITECTURE.md      # Protocol specification, capacity math & Mermaid flowcharts
├── include/
│   ├── bmp.h                # BMP header validation, capacity & chunked copy API
│   ├── common.h             # Protocol constants, LSB helpers & path/passcode validation
│   ├── decode.h             # Decoding pipeline structs & API
│   ├── encode.h             # Encoding pipeline structs & API
│   └── types.h              # Status & OperationType enums
├── sample_data/
│   ├── beautiful.bmp        # 1024x768 24-bit uncompressed BMP cover image (~288 KB capacity)
│   └── secret.txt           # Sample secret payload
├── src/
│   ├── bmp.c
│   ├── common.c
│   ├── decode.c
│   ├── encode.c
│   └── main.c
└── tests/
    ├── test_cli.sh          # End-to-end CLI integration tests
    └── test_unit.c          # C unit & boundary tests
```

---

## Quick Start

### Prerequisites

- GCC or Clang with ISO C11 support (on Windows, use WSL or MSYS2 MinGW64)
- GNU `make`
- `bash` and `cmp` (for CLI integration tests and demo)

### Build & Run Demo

```bash
# List all available Make targets
make help

# Build release binary (build/lsb_steg or build/lsb_steg.exe on Windows)
make all

# Run end-to-end demo (inspect -> encode -> decode -> byte-for-byte verify)
make demo
```

### Run Test Suites & Sanitizers

```bash
# Run C unit tests + Bash CLI integration tests
make test

# Build and run all tests with AddressSanitizer + UndefinedBehaviorSanitizer
make sanitize

# Clean build artifacts
make clean
```

---

## CLI Usage

```text
Usage:
  Encode : ./build/lsb_steg -e <cover.bmp> <secret_file> [stego.bmp] [-p <passcode>]
  Decode : ./build/lsb_steg -d <stego.bmp> [output_file] [-p <passcode>]
  Inspect: ./build/lsb_steg -i <image.bmp>
  Version: ./build/lsb_steg -v | --version
  Help   : ./build/lsb_steg -h | --help
```

### Examples

**1. Inspect a cover BMP image's embedding capacity:**

```bash
./build/lsb_steg -i sample_data/beautiful.bmp
```

**2. Encode a secret file into a cover BMP (default output `steged_img.bmp`):**

```bash
./build/lsb_steg -e sample_data/beautiful.bmp sample_data/secret.txt
```

**3. Encode with an explicit output file and passcode:**

```bash
./build/lsb_steg -e sample_data/beautiful.bmp sample_data/secret.txt stego.bmp -p mysecret
```

**4. Decode with passcode (auto-restoring extension when using default name or stem):**

```bash
# Creates decoded.txt
./build/lsb_steg -d stego.bmp -p mysecret

# Creates recovered.txt
./build/lsb_steg -d stego.bmp recovered -p mysecret

# Writes directly to custom_out.txt
./build/lsb_steg -d stego.bmp custom_out.txt -p mysecret
```

---

## Binary Embedding Layout

Each byte of embedded metadata and payload occupies the LSB of 8 consecutive pixel bytes starting immediately after the BMP header (`pixel_offset`):

```text
[ BMP Header (unmodified) ]
[ Passcode (0..64 B) | '*' Magic Delimiter (1 B) ]
[ Extension Length (uint32, 4 B) | Extension String (0..16 B) ]
[ Payload Length (uint32, 4 B)   | Secret File Data (N B)     ]
[ Remaining Cover Image Pixels (unmodified)                   ]
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for exact capacity equations, scanline padding rules, and pipeline flowcharts.

---

## Security Note

LSB steganography conceals the presence of a payload inside pixel LSBs, and the optional `-p <passcode>` option provides a signature check to reject casual or mismatched decode attempts. **It is not cryptographic encryption.** If you need strong confidentiality against steganalysis or inspection, encrypt your file first (for example with `age`, `gpg`, or `openssl`) and embed the encrypted archive. See [SECURITY.md](SECURITY.md) for details.

---

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.
