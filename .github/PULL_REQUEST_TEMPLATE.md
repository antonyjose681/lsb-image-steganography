## Summary

Briefly describe what this pull request changes and why.

## Changes

- [ ] Core C implementation (`include/`, `src/`)
- [ ] Tests (`tests/test_unit.c`, `tests/test_cli.sh`)
- [ ] Build / CI (`Makefile`, `.github/workflows/ci.yml`)
- [ ] Documentation (`README.md`, `docs/`)

## Verification Checklist

- [ ] `make clean && make all` builds with zero warnings under strict C11 flags
- [ ] `make test` passes (unit tests + CLI integration tests)
- [ ] `make sanitize` passes (AddressSanitizer + UndefinedBehaviorSanitizer)
- [ ] `make demo` passes byte-for-byte verification
- [ ] All modified files preserve LF line endings (`.editorconfig`)
