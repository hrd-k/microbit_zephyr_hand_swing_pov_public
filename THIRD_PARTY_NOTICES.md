# Third-party notices

This file separates author-owned project code from materials supplied by other
projects. The root MIT License applies to author-owned software only; it does
not relicense third-party materials.

## PixelMplus and M+ FONT LICENSE

WEB5 generated glyph data is derived from four pinned upstream input files:

- PixelMplus12 Regular: `src/bdf.d/mplus_f12r.bdf` for Latin and symbols.
- PixelMplus12 Bold: `src/bdf.d/mplus_j12b.bdf` for Japanese glyphs.
- Existing Bold-derived path: `src/bdf.d/mplus_f12b.bdf` for the frozen number
  implementation and predecessor comparisons.
- JIS mapping: `src/ucstable.d/JISX0213.TXT`.

Attribution:

- PixelMplus12 Regular supplies Latin and symbols.
- PixelMplus12 Bold supplies Japanese glyphs.
- The numbers use the frozen Bold-derived implementation.
- PixelMplus: Copyright (C) 2013 itouhiro.
- M+ FONTS: Copyright (C) 2002-2013 M+ FONTS PROJECT.
- The complete upstream text is copied unchanged at
  `licenses/MPLUS_LICENSE_E`; its source path and SHA-256 are recorded below.
- Upstream project: <https://github.com/itouhiro/PixelMplus>

Approved license source: the approved local PixelMplus checkout used during
offline preparation (the checkout is not distributed).

SHA-256:
`907e9f5ac24cba6ce2523cd2a66d6ba143e082c685344dfa8d30ef12f67410a0`

The pinned JIS mapping input `src/ucstable.d/JISX0213.TXT` contains separate
copyright notices for earthian@tama.or.jp, I'O, and Project X0213, including
“All Rights Reserved” wording. Its header also states: “You can use, modify,
distribute this table freely.” If the mapping source is redistributed, retain
those copyright and license lines. The public package uses the mapping
relationship during approved generation and does not redistribute the mapping
file itself. This mapping is not covered by the M+ license.

The generated bitmap tables and any derived glyph artifacts remain subject to
the upstream M+ FONT LICENSE. They are not author-owned software merely because
they are stored in this repository. The complete upstream license text is
copied unchanged at `licenses/MPLUS_LICENSE_E`; human review must still confirm
the exact notice and redistribution wording before public distribution.

## Zephyr and nRF Connect SDK

The verified v0.42 Target Build metadata identifies Zephyr revision
`3758bcbfa5cd749d977e2600b6687104b8948243`, Nordic HAL/nrfx revision
`5470822384781624efb2fda28cbc6a895a227677`, CMSIS revision
`4b96cbb174678dcd3ca86e11e1f24bc5f8726da0`, and ST HAL revision
`fb8e79d1a261fd02aadff7c142729f1954163cf3`. The project manifest imports
`sdk-nrf` at revision `v2.6.1`; the imported SDK checkout revision available to
the review was `eef645c4a31201df353fdff5447262d7675fa1c1`.

The actual linked image includes Zephyr RTOS objects, Nordic nrfx objects,
Zephyr's LIS2MDL driver and the ST `lis2mdl_reg.c` driver, CMSIS core headers,
Zephyr newlib hooks, GCC `libgcc`, and the toolchain's `libc_nano`. The verified
map does not show an `sdk-nrf` source object; imported NCS files are therefore
build context, not asserted linked content. The exact source paths and
configuration are recorded in
[docs/publication/THIRD_PARTY_LICENSE_AUDIT.md](docs/publication/THIRD_PARTY_LICENSE_AUDIT.md).

Applicable local license texts are included in `licenses/`:

- Zephyr Apache-2.0: `licenses/APACHE-2.0_ZEPHYR.txt`.
- Nordic nrfx BSD-3-Clause notice text:
  `licenses/BSD-3-Clause_Nordic_ST.txt` (Nordic copyright only; despite the
  legacy filename, this file no longer claims to contain ST copyright).
- ST LIS2MDL BSD-3-Clause notice text:
  `licenses/BSD-3-Clause_ST_LIS2MDL.txt`, including the 2021 copyright shown in
  the linked ST source and the exact conditions/disclaimer from the matching
  pinned ST module license.
- Nordic `LicenseRef-Nordic-5-Clause` text:
  `licenses/LicenseRef-Nordic-5-Clause.txt`.
- GCC Runtime Library Exception text for linked `libgcc`:
  `licenses/GCC_RUNTIME_LIBRARY_EXCEPTION.txt`.
- Newlib license text for linked `libc_nano` (newlib-nano; byte-identical to
  the SDK's newlib `COPYING.NEWLIB`): `licenses/NEWLIB_LICENSE.txt`.

These files preserve the local evidence; they are not a claim that every
transitive SDK file has been reviewed. The Nordic binary conditions,
the effective NCS closure, CMSIS header scope, and compiler/newlib runtime
terms remain subject to Human Review for the chosen distribution method. The
runtime files document installed SDK notices; they do not assert legal
clearance for every linked object or distribution boundary.

## Other runtime/build dependencies

The browser application has no declared npm runtime dependency and uses browser
Web Serial APIs. Node.js is used only for the local test scripts. Browser,
Zephyr, SDK, board, and toolchain licenses remain governed by their respective
upstream distributions.
