# Security Policy

## Scope & Threat Model

**LSB Image Steganography** is a C11 command-line utility for embedding arbitrary files into uncompressed 24-bit and 32-bit BMP images.

- **Data hiding vs. cryptography**: Least Significant Bit (LSB) embedding hides data in plain sight and the `-p <passcode>` flag embeds a plain signature prefix to prevent accidental or unauthorized decoding. It is **not** a cryptographic cipher. For sensitive data, encrypt the payload first (e.g., with `age`, `gpg`, or `openssl`) before embedding.
- **Untrusted BMP inputs**: The BMP parser and LSB decoder are hardened against malformed headers, integer overflows, out-of-bounds payload lengths, unsafe decoded file extensions (path traversal), directory paths, and same-file overwrites, and are continuously tested under AddressSanitizer (`ASan`) and UndefinedBehaviorSanitizer (`UBSan`).

## Supported Versions

Security fixes are applied to the latest commit on the `main` branch.

## Reporting a Vulnerability

If you discover a memory safety issue, parser crash, path-handling vulnerability, or other security bug:

1. Please **do not** open a public issue with exploit details for unpatched high-severity issues.
2. Use GitHub's **Private Vulnerability Reporting** (under the repository's **Security** tab) if enabled, or contact the repository maintainer directly.
3. Include a minimal reproducer (command line + crafted input or steps) and compiler/OS details.
