# Flow Ledger — `dubiousconst282/GLimpSW`

## Metadata
- Upstream: `dubiousconst282/GLimpSW` (`main` @ `2f91560`)
- Topic: Fix `R11G11B10f::PackF11` / `PackF10` upper clamp bit-overflow & Inf/NaN emission
- License: `MIT` (root `LICENSE.md`; no per-file copyleft headers in `src/SwRast/Texture.h`)
- AI policy: None stated; no `CONTRIBUTING.md`, `AGENTS.md`, `CLAUDE.md`, `.github/`
- DCO/CLA: None
- Open PRs: 0
- Formatter: `.clang-format` (Google base, IndentWidth 4, ColumnLimit 140, PointerAlignment Left)
- Compiler: Clang 23.1.5 (`CC=clang CXX=clang++`); GCC fails on `__builtin_vectorelements` in `src/SwRast/SIMD.h:25`
- Host CPU: AMD Ryzen 9 7900X3D (x86-64 Linux, AVX-512F/DQ/BW/VL/VBMI2)

## Step 1: Shipped Baseline & Red-on-Upstream Repro
- Unmodified upstream built cleanly with Clang 23.1.5 (`SwRast`, `BenchmarkApp`, 27s).
- Red-on-upstream targeted regression (19 cases, non-UB bit-cast inputs): **12 failure(s)**
  - `65536_exp31`: `0xF81F03E0` (expected `0xF7FEFFDF`) — `[R:0x7C0 vs 0x7BF, G:0x7C0 vs 0x7BF, B:0x3E0 vs 0x3DF]`
  - `G_131072_bleed`: `0x00200000` (expected `0x001EFC00`) — `[R:0x001 vs 0x000, G:0x000 vs 0x7BF, B:0x000 vs 0x000]`
  - `G_0x57FC0000_bleed`: `0x003FF800` (expected `0x001EFC00`) — `[R:0x001 vs 0x000, G:0x7FE vs 0x7BF, B:0x000 vs 0x000]`
  - `G_pos_Inf`: `0x003FF800` (expected `0x001EFC00`) — `[R:0x001 vs 0x000, G:0x7FE vs 0x7BF, B:0x000 vs 0x000]`
  - `G_pos_qNaN`: `0x003FF800` (expected `0x001EFC00`) — `[R:0x001 vs 0x000, G:0x7FE vs 0x7BF, B:0x000 vs 0x000]`
  - `R_pos_Inf`: `0xFFC00000` (expected `0xF7E00000`) — `[R:0x7FE vs 0x7BF]`
  - `B_129024_exp31`: `0x000003FF` (expected `0x000003DF`) — `[B:0x3FF vs 0x3DF]`
  - `B_pos_Inf`: `0x000003FF` (expected `0x000003DF`) — `[B:0x3FF vs 0x3DF]`
  - `R1_G_pos_Inf`: `0x783FF800` (expected `0x781EFC00`) — `[R:0x3C1 vs 0x3C0, G:0x7FE vs 0x7BF]` (`R=1.0f` corrupted to `1.01562f`!)
  - `all_pos_Inf`: `0xFFFFFBFF` (expected `0xF7FEFFDF`) — `[R:0x7FF, G:0x7FE, B:0x3FF]`
  - `all_pos_qNaN`: `0xFFFFFBFF` (expected `0xF7FEFFDF`) — `[R:0x7FF, G:0x7FE, B:0x3FF]`
- Red-on-upstream exhaustive `2^32` float32 bit-pattern sweep (4,294,967,296 inputs):
  - `f11_err=947781632`
  - `f10_err=947912704`
  - `r_bleed=939524096` (all `0x48000000..0x7FFFFFFF`!)
  - `exp31_f11=687865856`
  - `exp31_f10=947912704`
  - Note: `947,912,704 - 947,781,632 = 131,072` values in `[0x487A0000..0x487BFFFF]` wrap their low 11 bits back to `0x7BF` while still setting bit 11 (R bleed)!

## Step 2: Rattle Proofs (`rattle_opt/`)
- Crates: `//base:glimpsw_base`, `//opt:glimpsw_opt`, `//:glimpsw_bridge`
- Trust tier: `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unsafe` blocks** (only `#[unsafe(no_mangle)]` C ABI export attributes)
- Reused `@rattle_dsp_proofs//dsp_core`: `load_u32x8`, `store_u32x8`, `bit_and_two_pow_sub_one`, `each_item_nat_lt`, `get_elem_to_get_or`, `get_or_set_step`, `get_or-map-lt`, `get_or_replicate`, `u_bin_lane`, `u_splat_lane`.
- `dup_scan.py --min 2 --extra rattle_opt`: **0 duplicates**
- Proved properties (Regime A, exact bit-pattern semantics over `ℕ`/`ℤ`):
  - `pack_f11_bound` (`≤ 0x7BF`), `pack_f10_bound` (`≤ 0x3DF`)
  - `pack_f11_exp_finite` (`exp ≤ 30`), `pack_f10_exp_finite` (`exp ≤ 30`)
  - `pack_or_eq_add` & `pack_r_iso`/`pack_g_iso`/`pack_b_iso` (exact disjoint channel isolation)
  - `pack_f11_mono` / `pack_f10_mono` (monotonic on all non-negative float32 bit patterns)
  - `pack_f11_unpack_f11_rt` / `pack_f10_unpack_f10_rt` / `pack_r11g11b10f_roundtrip` (exact round-trip on all valid finite texels)
  - `signed_clamp_eq_clamp_f32_bits` & `clamp_u32x8_lane` (links `i32x8` signed clamp directly to `clamp_f32_bits`)
  - `pack_r11g11b10f_batch_opt` & `unpack_r11g11b10f_batch_opt` (8-lane AVX2 SIMD + scalar tail ≡ exact specs)
- `bazel test --nocache_test_results //base/... //opt/...`: `//base:glimpsw_base_test PASSED`, `//opt:glimpsw_opt_test PASSED`
- `bazel build //:glimpsw_bridge //:libglimpsw_rattle.so`: succeeded
- Codegen (`objdump -d bazel-bin/libglimpsw_rattle.so`): emits `vpmaxsd`, `vpminsd`, `vpsubd`, `vpsrld`, `vpslld` on `ymm` registers; 0 `ud2` traps in hot loops (only entry-point slice-length abort guards).
- Rattle planted-bug check (`0x477E_0000_i32` -> `0x57FC_0000_i32` in `opt/src/lib.rt`): REFUSED (`exit 1`, type mismatch `1199439872` vs `1476132864`); restored -> PASS.

## Step 3: Native Fix & Multi-Target Verification
- Branch: `fix/r11g11b10f-clamp-overflow` (off `upstream/main` @ `2f91560`)
- Patch: `src/SwRast/Texture.h` (2 lines changed):
  - `PackF11`: upper clamp `0x57FC0000` -> `0x477E0000` (`65024.0f`, max finite F11 `0x7BF`)
  - `PackF10`: upper clamp `0x47FC0000` -> `0x477C0000` (`64512.0f`, max finite F10 `0x3DF`)
- Full upstream build (`SwRast`, `BenchmarkApp`, Clang 23.1.5): clean pass
- Formatter check (`clang-format --lines=163:173 src/SwRast/Texture.h`): `CLANG_FORMAT_CLEAN`
- ASan + UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer`): 0 failures (19 targeted + 2048 round-trip/FFI parity)
- Exhaustive `2^32` float32 bit-pattern check (4,294,967,296 inputs, Clang 23.1.5 `-O3 -march=native -mprefer-vector-width=512 -ffast-math -fno-stack-protector`, CPU 0):
  - `f11_err=0 f10_err=0 r_bleed=0 exp31_f11=0 exp31_f10=0`
- Targeted regression (19 cases): 0 failure(s)
- Finite round-trip + unpack FFI parity (2048 texels): 0 failure(s)
- Native planted-bug checks:
  - Revert `PackF11` `0x477E0000 -> 0x57FC0000`: caught (`PB1_EXIT=1`)
  - Revert `PackF10` `0x477C0000 -> 0x47FC0000`: caught (`PB2_EXIT=1`, 5 failures)
- Pinned CPU-0 benchmark (`taskset -c 0`, N=65536 texels, 30 rounds median after 5 warmup, Clang 23.1.5):
  - `native_avx512`: `12.84 us/call`
  - `rattle_base_scalar`: `67.17 us/call`
  - `rattle_opt_avx2`: `16.01 us/call` (`opt/base = 4.20x`)
- Cross-architecture / emulation: not tested (upstream uses AVX-512 intrinsics unconditionally).

