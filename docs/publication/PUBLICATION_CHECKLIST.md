# Public publication checklist

This is a preparation checklist only. The development repository remains
PRIVATE. No repository, release, tag, push, or visibility change is authorized
by this document.

## Positive allowlist

Proposed public source distribution contents:

- `LICENSE`, `README.md`, `THIRD_PARTY_NOTICES.md`, `west.yml`, `CMakeLists.txt`,
  `prj.conf`
- `licenses/MPLUS_LICENSE_E`, `licenses/APACHE-2.0_ZEPHYR.txt`,
  `licenses/BSD-3-Clause_Nordic_ST.txt`,
  `licenses/BSD-3-Clause_ST_LIS2MDL.txt`,
  `licenses/GCC_RUNTIME_LIBRARY_EXCEPTION.txt`,
  `licenses/NEWLIB_LICENSE.txt`, and
  `licenses/LicenseRef-Nordic-5-Clause.txt`
- `src/` production source and headers
- `conf/`, `overlays/`, and other board/build configuration needed for the
  documented build
- `webapp/` application, tests, and `webapp/README.md`
- `docs/publication/` public guides, draft notes, and this checklist
- selected current planning and requirements documents only when human review
  approves their public suitability
- `tools/generate_web5_glyphs.mjs` and public test/tool files needed to explain
  reproducibility

## Explicit exclusions

Do not export `.git`, Git history, internal handovers, private development logs,
credentials, tokens, personal data, unneeded experiment records, local upstream
font checkouts, build outputs, UART traces containing private data, or temporary
out directories. Review every generated artifact before copying it.

## Gates before an actual release

- Human reviews the four pinned font inputs and complete M+ attribution.
- Human reproduces the board-specific build and flash procedure.
- Human confirms the exact firmware hash and intended public file set.
- Human reviews dependency licenses and any generated glyph redistribution.
- Human resolves the remaining Nordic/NCS, CMSIS, ST year-scope, and
  compiler/runtime applicability questions recorded in
  `docs/publication/THIRD_PARTY_LICENSE_AUDIT.md`.
- Human decides whether draft release notes and article placeholders are ready.
- Human performs all repository, visibility, tag, release, and publication
  actions separately.
