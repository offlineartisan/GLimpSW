# Target Sheet — `dubiousconst282/GLimpSW`

## Integration & Policy Rules
- **Repository:** `dubiousconst282/GLimpSW` (checkout: `/home/offlineartisan/code/rattle-scratchpad/GLimpSW`)
- **PR base branch:** `main` (HEAD `2f91560`)
- **Root license:** `MIT` (`LICENSE.md`, Copyright (c) 2023 dubiousconst282)
- **Target file license:** `src/SwRast/Texture.h` — no separate header; covered by root `MIT` license.
- **Copyleft / `rattle-opt` publishing:** Permissive (`MIT`). Safe to push `rattle-opt` to fork with `--push-rattle-opt` after running `sanitize_rattle_opt.py`.
- **AI policy:** None stated in `README.md`; no `CONTRIBUTING.md`, `AGENTS.md`, `CLAUDE.md`, or `.github/` templates exist.
- **DCO / CLA:** None detected.
- **Open / overlapping PRs:** 0 open PRs (`gh pr list --repo dubiousconst282/GLimpSW --state open`).
- **Formatter:** `.clang-format` (Google base, `IndentWidth: 4`, `ColumnLimit: 140`, `PointerAlignment: Left`). Installed: `clang-format version 23.1.5`.
- **Issue-first requirement:** None.

## Target Function & Defect Analysis
- **Target location:** `src/SwRast/Texture.h:142-204`
- **Target symbols:** `swr::pixfmt::R11G11B10f::PackF11`, `swr::pixfmt::R11G11B10f::PackF10` (called by `R11G11B10f::Pack`)
- **Shipped callers:**
  - `src/SwRast/Shading.cpp:715` (`halfDiffuseMap[groupTileOffset] = swr::pixfmt::R11G11B10f::Pack(irradiance)`)
  - `src/SwRast/Shading.cpp:1577` (`simd::store(&irradianceData[i], swr::pixfmt::R11G11B10f::Pack(newIrradiance))`)
  - `src/SwRast/ImageHelpers.cpp:62` (`texutil::LoadImageHDR` -> `tex->WriteTile`)
  - `src/SwRast/ImageHelpers.cpp:96` (`texutil::LoadOctahedronFromPanoramaHDR` -> `octTex->WriteTile`)
  - `src/SwRast/Texture.h:701` (`Texture2D::GenerateMip` -> `WriteTile(Format::Pack(avg), ...)`)
- **Defects in upstream (`2f91560`):**
  1. `PackF11` clamps signed float32 bit patterns to `[0x38000000, 0x57FC0000]`.
     - `0x57FC0000` is `5.5415386e14f` (not `130048.0f`, which is `0x47FE0000`).
     - `(0x57FC0000 - 0x38000000) >> 17 = 0xFFE` (12 bits, overflowing the 11-bit channel field).
     - Any G input `>= 131072.0f` (`0x48000000`, including `+Inf` and positive `NaN`) sets bit 11 in `PackF11(value.y)`, so `PackF11(value.y) << 10` sets bit 21 and corrupts the neighboring R channel. For `G = 131072.0f`, G wraps to `0x000` (`UnpackF11` returns `2^-15`) while R's LSB is flipped.
     - Any R or G input `>= 65536.0f` (`0x47800000`) emits exponent `31` (Inf/NaN in R11G11B10f).
  2. `PackF10` clamps signed float32 bit patterns to `[0x38000000, 0x47FC0000]` (`129024.0f`).
     - `(0x47FC0000 - 0x38000000) >> 18 = 0x3FF` (exponent `31`, mantissa `31` = NaN in R11G11B10f).
     - Any B input `>= 65536.0f` (`0x47800000`, including `+Inf` and positive `NaN`) emits exponent `31` (Inf/NaN).
- **Fix:**
  - `PackF11`: clamp upper bound to `0x477E0000` (`65024.0f`, max finite 11-bit float `0x7BF = (30 << 6) | 63`).
  - `PackF10`: clamp upper bound to `0x477C0000` (`64512.0f`, max finite 10-bit float `0x3DF = (30 << 5) | 31`).
  - Unchanged behavior: negative values (including `-0.0f`, `-Inf`, negative NaNs) and values `< 2^-15` (`+0.0f`, subnormals) clamp to `0x38000000` (`0`). Positive NaNs and `+Inf` clamp to max finite (`0x7BF` / `0x3DF`), preserving the existing branchless 2-op clamp design (`vpmaxsd` + `vpminsd`) documented in `Texture.h:161`.
  - Cost: 2 immediate constants changed in-place; 0 extra instructions, 0 extra bytes, 0 extra stack.
- **Explicitly out of scope for this PR:** `SetPixels`/`GetPixels` SIMD tiling and `Rasterizer.cpp:466`.

## Numerical Contract
- **Regime A (Exact integer bit-pattern semantics over `ℕ` / `ℤ`):**
  - `pack_f11(x) ∈ [0, 0x7BF]` (fits in 11 bits, exponent `∈ [0, 30]`).
  - `pack_f10(x) ∈ [0, 0x3DF]` (fits in 10 bits, exponent `∈ [0, 30]`).
  - Exact disjoint channel isolation: `(pack(r, g, b) >> 21) == pack_f11(r)`, `((pack(r, g, b) >> 10) & 0x7FF) == pack_f11(g)`, `(pack(r, g, b) & 0x3FF) == pack_f10(b)`.
  - Exact round-trip on all valid finite packed texels: `pack_f11(unpack_f11(c)) == c` for `c ≤ 0x7BF`, `pack_f10(unpack_f10(c)) == c` for `c ≤ 0x3DF`.
  - Monotonic on all non-negative IEEE-754 float32 bit patterns (`x < 0x80000000`).

## Execution Targets & Build Environment
- **Host CPU:** AMD Ryzen 9 7900X3D (x86-64 Linux, AVX-512F/DQ/BW/VL/VBMI2)
- **Compiler:** Clang 23.1.5 (`CC=clang CXX=clang++`); GCC is unsupported upstream due to `__builtin_vectorelements` in `src/SwRast/SIMD.h:25`.
- **Flags:** `-std=c++20 -O3 -march=native -mprefer-vector-width=512 -ffast-math -Wno-unused -Wsign-conversion -fno-stack-protector`
- **Build targets:** `SwRast`, `BenchmarkApp` (upstream has no unit test suite).
- **Verification plan:**
  1. Exhaustive verification over all `2^32` (4,294,967,296) float32 bit patterns for both `PackF11` and `PackF10`.
  2. Red-on-upstream regression test showing channel bleed from `G` into `R` and `exp=31` emission in `PackF11`/`PackF10`, turning green after the fix.
  3. Full round-trip test over all `2048` F11 codes and `1024` F10 codes.
  4. Native planted-bug check (reverting each constant individually).
  5. Direct C++ FFI parity against `libglimpsw_rattle.so` (`base` and `opt`).
  6. ASan + UBSan clean run on the regression/exhaustive test.
  7. Pinned CPU-0 benchmark comparing upstream vs patched `Pack`/`Unpack` and `rattle-base`/`rattle-opt` FFI.
  8. Cross-check codegen (`-fstack-usage` and `objdump`).
  9. Emulation / other architectures: not tested (upstream uses AVX-512 intrinsics unconditionally).
