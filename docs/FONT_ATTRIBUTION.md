# WEB5 bitmap glyph attribution

The generated WEB5 bitmap tables are derived from approved PixelMplus/M+ input
materials. The project does not claim ownership of these third-party font
materials.

- Latin and symbols: PixelMplus12 Regular.
- Japanese: PixelMplus12 Bold.
- Numbers: frozen Bold-derived implementation. Single-digit and two-digit
  number layout remains the established implementation.
- PixelMplus: Copyright (C) 2013 itouhiro.
- M+ FONTS: Copyright (C) 2002-2013 M+ FONTS PROJECT.
- License: M+ FONT LICENSE, including its permission, attribution, and
  warranty terms. The complete text is included at
  `licenses/MPLUS_LICENSE_E`.
- Upstream project: <https://github.com/itouhiro/PixelMplus>

`tools/generate_web5_glyphs.mjs` pins four approved upstream input files:

1. `src/bdf.d/mplus_f12r.bdf` — Latin/symbol Regular source.
2. `src/bdf.d/mplus_f12b.bdf` — frozen Bold-derived predecessor/number source.
3. `src/bdf.d/mplus_j12b.bdf` — Japanese Bold source.
4. `src/ucstable.d/JISX0213.TXT` — Unicode-to-JIS mapping data.

The JIS mapping file contains its own 2001/2009 copyright and “All Rights
Reserved” notices. It is separately identified for human license review and
is not silently treated as M+ font material.

The generator verifies the pinned SHA-256 values offline and emits derived
bitmap data and review artifacts. No upstream font file is copied into the
repository by the generator. The generated data remains subject to the
upstream M+ FONT LICENSE; it is not covered by the project's MIT notice.

The complete license text is copied from
`/tmp/web5-v038-pixelmplus-approved-20261202/misc/mplus_bitmap_fonts/LICENSE_E`.
SHA-256: `907e9f5ac24cba6ce2523cd2a66d6ba143e082c685344dfa8d30ef12f67410a0`.
