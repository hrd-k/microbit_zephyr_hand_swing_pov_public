# WEB5 v0.42 third-party license audit

Status: offline technical evidence for Human Review. This is not legal
clearance and does not assert complete compliance for the entire installed
SDK. No source tree or compiler toolchain is redistributed by this audit.

## Build identity and source closure

Evidence is from the approved verified v0.42 Target Build under
`out/web5_v042_20261203/target_build/`, not the generic `build/` directory:

- board: `bbc_microbit_v2`; SoC: `nRF52833_QIAA`;
- `compile_commands.json`, `zephyr.map`, `CMakeCache.txt`, and
  `zephyr/.config` agree on the project root, board, Nordic configuration, and
  compiler `/opt/toolchains/zephyr-sdk-0.17.4`;
- firmware SHA-256:
  `924800fbe8ffde1c82abe41489adc1a69aba1e2848e7ea4b95a63f0db27d0d07`;
- no fresh Target Build was run for this notice preparation.

The map shows the following actual linked categories: project objects;
Zephyr kernel, drivers, architecture, storage, and library objects; Nordic
nrfx objects (`system_nrf52833.c`, `nrfx_glue.c`, `nrfx_flag32_allocator.c`,
`nrfx_gppi_ppi.c`, `nrfx_clock.c`, `nrfx_gpiote.c`, `nrfx_nvmc.c`,
`nrfx_ppi.c`, `nrfx_twim.c`, and `nrfx_twi_twim.c`); Zephyr's LIS2MDL driver;
ST's `lis2mdl_reg.c`; Zephyr newlib hooks; GCC `libgcc`; and `libc_nano`.
CMSIS appears in compiler include paths as headers; no CMSIS C source object is
listed in the verified compile commands. `sdk-nrf` is imported by `west.yml`,
but no NCS source object is shown in the verified map.

## Component evidence

| Component / actual scope | Source path and revision | SPDX / license evidence | Copyright holder | Conditions and notice | Confidence | Unresolved issue |
|---|---|---|---|---|---|---|
| Zephyr RTOS; linked kernel, arch, drivers, storage, and libraries | `/workspaces/zephyr`; revision `3758bcbfa5cd749d977e2600b6687104b8948243` | `Apache-2.0`; exact local text `/workspaces/zephyr/LICENSE`, shipped as `licenses/APACHE-2.0_ZEPHYR.txt` | Zephyr contributors; file-level notices vary | Apache redistribution conditions require the license and applicable notices; modified files need notices | High for observed source and license text | Complete effective closure and NOTICE scope for the exact HEX remain Human Review |
| Nordic nrfx HAL; actual linked nrfx objects and headers | `/workspaces/modules/hal/nordic/nrfx`; revision `5470822384781624efb2fda28cbc6a895a227677` | `BSD-3-Clause` in compiled source headers; exact local notice text shipped as `licenses/BSD-3-Clause_Nordic_ST.txt` | Nordic Semiconductor ASA | Retain copyright, conditions, disclaimer, and no-endorsement term for applicable source/binary distribution; legacy filename contains Nordic text only | High for identified nrfx objects | Confirm whether any additional Nordic notice applies to the final HEX boundary |
| Nordic SoC system object | `/workspaces/modules/hal/nordic/nrfx/mdk/system_nrf52833.c`; same Nordic revision | `BSD-3-Clause` in the source header | Nordic Semiconductor ASA | Same BSD-3-Clause notice conditions | High | None for the observed header; package/legal boundary remains reviewable |
| CMSIS core headers; included, no compiled CMSIS C source observed | `/workspaces/modules/hal/cmsis/CMSIS/Core/Include`; revision `4b96cbb174678dcd3ca86e11e1f24bc5f8726da0` | `Apache-2.0` in `/workspaces/modules/hal/cmsis/LICENSE.txt` | Arm / CMSIS contributors as stated by the local license | Preserve applicable Apache license and attribution notices if the headers are distributed | Medium | Exact header subset and whether the HEX distribution requires a separate CMSIS notice |
| ST LIS2MDL register driver; linked `lis2mdl_reg.c` | `/workspaces/modules/hal/st/sensor/stmemsc/lis2mdl_STdC/driver/lis2mdl_reg.c`; ST revision `fb8e79d1a261fd02aadff7c142729f1954163cf3` | Source header states ST BSD 3-Clause and `Copyright (c) 2021 STMicroelectronics`; matching `/workspaces/modules/hal/st/sensor/stmemsc/LICENSE`; shipped as `licenses/BSD-3-Clause_ST_LIS2MDL.txt` | STMicroelectronics | Preserve the 2021 source copyright and the matching module BSD-3-Clause conditions/disclaimer | High for compiled source | Human confirms final binary notice treatment; source and module license copyright years differ (2021 vs 2019) |
| Zephyr LIS2MDL driver; linked `lis2mdl.c` and `lis2mdl_trigger.c` | `/workspaces/zephyr/drivers/sensor/lis2mdl`; Zephyr revision above | `Apache-2.0` in source headers | STMicroelectronics; Zephyr file authors | Apache license and applicable attribution notices | High | Complete binary notice boundary remains Human Review |
| NCS import; no NCS source object observed in map | `west.yml` revision `v2.6.1`; local checkout revision `eef645c4a31201df353fdff5447262d7675fa1c1` | Local SDK license includes `LicenseRef-Nordic-5-Clause`; exact text shipped as `licenses/LicenseRef-Nordic-5-Clause.txt` | Nordic Semiconductor ASA | Preserve as provenance/conditional notice only; do not treat it as a blanket license for project-owned source | Medium for import context, low for image applicability | This bounded review records only that no directly linked sdk-nrf source object was observed; no new NCS investigation |
| Compiler/runtime objects; linked `libgcc`, `libc_nano`, and Zephyr newlib hooks | `/opt/toolchains/zephyr-sdk-0.17.4`; GCC `12.2.0` paths shown in `zephyr.map` | Exact installed originals copied byte-for-byte as `licenses/GCC_RUNTIME_LIBRARY_EXCEPTION.txt` (`gcc/COPYING.RUNTIME`) and `licenses/NEWLIB_LICENSE.txt` (`newlib-nano/COPYING.NEWLIB`; identical to `newlib/COPYING.NEWLIB`) | GCC/newlib and toolchain distributors | These files document the installed runtime notices; the toolchain itself is build-only and is not shipped | Medium for notice text; legal boundary remains human review | Human confirms applicability to the distributed HEX and exact object-level obligations |

## Distribution boundary

The public ZIPs contain project source, the verified HEX, and these notice
texts; they do not contain Zephyr, NCS, HAL, CMSIS, or compiler source trees.
The root MIT notice remains limited to project-owned software. The M+ license
remains separate at `licenses/MPLUS_LICENSE_E`, and JIS mapping terms remain
separate and `REVIEW_REQUIRED` because the mapping source is not redistributed.

## Human decisions required

1. Confirm the effective Nordic/NCS and CMSIS notice closure for the chosen
   source and HEX distribution.
2. Confirm applicability of the installed GCC/newlib runtime notices to the
   distributed HEX, including `libgcc`, newlib, and `libc_nano` terms.
3. Confirm the M+ derived-glyph and JIS mapping distribution boundary.
4. Make the separate Human legal/publication decision. This audit intentionally
   leaves the license gate `REVIEW_REQUIRED`.
