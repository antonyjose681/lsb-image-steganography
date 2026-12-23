# Contributing

Thank you for your interest in contributing to **LSB Image Steganography**!

## Development Standards

- **Language Standard**: Strict ISO C11 (`-std=c11 -Wall -Wextra -Werror -pedantic -Wshadow -Wvla`).
- **Memory & Undefined Behavior**: Zero Variable-Length Arrays (VLAs), fixed-size streaming buffers, and clean runs under AddressSanitizer (`-fsanitize=address`) and UndefinedBehaviorSanitizer (`-fsanitize=undefined`).
- **Portability**: Always open files in binary mode (`"rb"` / `"wb"`), use fixed-width `<stdint.h>` integer types, and keep LF line endings (see `.editorconfig`).
- **Testing**: Add or update unit tests in `tests/test_unit.c` and CLI integration tests in `tests/test_cli.sh` for any new behavior or bug fix.

## Verification Checklist

Before opening a pull request, make sure all targets pass cleanly:

```bash
make clean
make all
make test
make sanitize
make demo
```
