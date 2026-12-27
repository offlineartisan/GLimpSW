// SPDX-License-Identifier: MIT
// Direct C++ FFI parity, regression, exhaustive 2^32 bit-pattern verifier, and benchmark
// harness comparing swr::pixfmt::R11G11B10f against libglimpsw_rattle.so (base + opt).

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>

#include "Texture.h"
#include "glimpsw_rattle.h"

static inline float u2f(uint32_t u) {
    float x;
    std::memcpy(&x, &u, sizeof(x));
    return x;
}
static inline uint32_t f2u(float x) {
    uint32_t u;
    std::memcpy(&u, &x, sizeof(u));
    return u;
}

static inline uint32_t ref_pack_f11(uint32_t bits) {
    if (bits >= 0x80000000u || bits < 0x38000000u) return 0u;
    if (bits > 0x477E0000u) return 0x7BFu;
    return (bits - 0x38000000u) >> 17;
}

static inline uint32_t ref_pack_f10(uint32_t bits) {
    if (bits >= 0x80000000u || bits < 0x38000000u) return 0u;
    if (bits > 0x477C0000u) return 0x3DFu;
    return (bits - 0x38000000u) >> 18;
}

int main(int argc, char** argv) {
    bool do_exhaustive = (argc > 1 && std::strcmp(argv[1], "--exhaustive") == 0);
    bool do_bench = (argc > 1 && std::strcmp(argv[1], "--bench") == 0);

    // 1. Targeted regression cases (including channel bleed and exp=31 Inf/NaN).
    struct Case {
        const char* name;
        uint32_t r, g, b;
    };
    const Case cases[] = {
        { "zero",               0x00000000u, 0x00000000u, 0x00000000u },
        { "neg_and_-Inf_-NaN",  0xBF800000u, 0xFF800000u, 0xFFC00000u },
        { "subnormal_pos",      0x00000001u, 0x007FFFFFu, 0x37FFFFFFu },
        { "min_f11_f10",        0x38000000u, 0x38000000u, 0x38000000u },
        { "normal_1_2_4",       0x3F800000u, 0x40000000u, 0x40800000u },
        { "max_finite",         0x477E0000u, 0x477E0000u, 0x477C0000u },
        { "just_below_65536",   0x477FFFFFu, 0x477FFFFFu, 0x477FFFFFu },
        { "65536_exp31",        0x47800000u, 0x47800000u, 0x47800000u },
        { "G_131072_bleed",     0x00000000u, 0x48000000u, 0x00000000u },
        { "G_0x57FC0000_bleed", 0x00000000u, 0x57FC0000u, 0x00000000u },
        { "G_pos_Inf",          0x00000000u, 0x7F800000u, 0x00000000u },
        { "G_pos_qNaN",         0x00000000u, 0x7FC00000u, 0x00000000u },
        { "R_pos_Inf",          0x7F800000u, 0x00000000u, 0x00000000u },
        { "B_129024_exp31",     0x00000000u, 0x00000000u, 0x47FC0000u },
        { "B_pos_Inf",          0x00000000u, 0x00000000u, 0x7F800000u },
        { "R1_G_pos_Inf",       0x3F800000u, 0x7F800000u, 0x00000000u },
        { "R_max_G_pos_Inf",    0x477E0000u, 0x7F800000u, 0x00000000u },
        { "all_pos_Inf",        0x7F800000u, 0x7F800000u, 0x7F800000u },
        { "all_pos_qNaN",       0x7FC00000u, 0x7FC00000u, 0x7FC00000u },
    };
    const size_t ncases = sizeof(cases) / sizeof(cases[0]);

    std::vector<uint32_t> vr(ncases), vg(ncases), vb(ncases);
    std::vector<uint32_t> dst_cpp(ncases), dst_base(ncases), dst_opt(ncases);
    for (size_t i = 0; i < ncases; ++i) {
        vr[i] = cases[i].r;
        vg[i] = cases[i].g;
        vb[i] = cases[i].b;
    }

    // Run native C++ AVX-512 Pack (padded to 16 lanes).
    for (size_t i = 0; i < ncases; i += 16) {
        v_float3 vf{};
        for (size_t l = 0; l < 16; ++l) {
            size_t idx = (i + l < ncases) ? (i + l) : 0;
            vf.x[l] = u2f(vr[idx]);
            vf.y[l] = u2f(vg[idx]);
            vf.z[l] = u2f(vb[idx]);
        }
        v_uint vp = swr::pixfmt::R11G11B10f::Pack(vf);
        for (size_t l = 0; l < 16 && i + l < ncases; ++l) {
            dst_cpp[i + l] = vp[l];
        }
    }

    glimpsw_pack_r11g11b10f_batch_base(vr.data(), ncases, vg.data(), ncases, vb.data(), ncases, dst_base.data(), ncases, ncases);
    glimpsw_pack_r11g11b10f_batch_opt(vr.data(), ncases, vg.data(), ncases, vb.data(), ncases, dst_opt.data(), ncases, ncases);

    int failures = 0;
    for (size_t i = 0; i < ncases; ++i) {
        uint32_t exp_r = ref_pack_f11(vr[i]);
        uint32_t exp_g = ref_pack_f11(vg[i]);
        uint32_t exp_b = ref_pack_f10(vb[i]);
        uint32_t expected = (exp_r << 21) | (exp_g << 10) | exp_b;

        if (dst_base[i] != expected || dst_opt[i] != expected) {
            printf("FAIL RATTLE case=%s cpp=0x%08X base=0x%08X opt=0x%08X expected=0x%08X\n",
                   cases[i].name, dst_cpp[i], dst_base[i], dst_opt[i], expected);
            failures++;
        }
        if (dst_cpp[i] != expected) {
            printf("FAIL NATIVE case=%s got=0x%08X expected=0x%08X [R:0x%03X vs 0x%03X, G:0x%03X vs 0x%03X, B:0x%03X vs 0x%03X]\n",
                   cases[i].name, dst_cpp[i], expected,
                   (dst_cpp[i] >> 21) & 0x7FFu, exp_r,
                   (dst_cpp[i] >> 10) & 0x7FFu, exp_g,
                   dst_cpp[i] & 0x3FFu, exp_b);
            failures++;
        }
    }
    printf("Targeted regression (%zu cases): %d failure(s)\n", ncases, failures);

    // 2. Round-trip verification on all finite packed codes + unpack FFI parity.
    int rt_failures = 0;
    std::vector<uint32_t> rt_src(2048), rt_r(2048), rt_g(2048), rt_b(2048);
    std::vector<uint32_t> rt_r_opt(2048), rt_g_opt(2048), rt_b_opt(2048);
    for (uint32_t i = 0; i < 2048; ++i) {
        uint32_t r_c = (i <= 0x7BFu) ? i : 0x7BFu;
        uint32_t g_c = (1983u >= i) ? (1983u - i) : 0u;
        uint32_t b_c = (i <= 0x3DFu) ? i : 0x3DFu;
        rt_src[i] = (r_c << 21) | (g_c << 10) | b_c;
    }
    glimpsw_unpack_r11g11b10f_batch_base(rt_src.data(), 2048, rt_r.data(), 2048, rt_g.data(), 2048, rt_b.data(), 2048, 2048);
    glimpsw_unpack_r11g11b10f_batch_opt(rt_src.data(), 2048, rt_r_opt.data(), 2048, rt_g_opt.data(), 2048, rt_b_opt.data(), 2048, 2048);

    for (size_t i = 0; i < 2048; i += 16) {
        v_uint vp{};
        for (size_t l = 0; l < 16; ++l) vp[l] = rt_src[i + l];
        v_float3 uf = swr::pixfmt::R11G11B10f::Unpack(vp);
        v_uint rp = swr::pixfmt::R11G11B10f::Pack(uf);
        for (size_t l = 0; l < 16; ++l) {
            size_t idx = i + l;
            if (f2u(uf.x[l]) != rt_r[idx] || f2u(uf.y[l]) != rt_g[idx] || f2u(uf.z[l]) != rt_b[idx]) rt_failures++;
            if (rt_r[idx] != rt_r_opt[idx] || rt_g[idx] != rt_g_opt[idx] || rt_b[idx] != rt_b_opt[idx]) rt_failures++;
            if (rp[l] != rt_src[idx]) rt_failures++;
        }
    }
    printf("Finite round-trip + unpack FFI parity (2048 texels): %d failure(s)\n", rt_failures);
    failures += rt_failures;

    // 3. Exhaustive check over ALL 2^32 float32 bit patterns using AVX-512!
    if (do_exhaustive) {
        uint64_t f11_err = 0, f10_err = 0, r_bleed = 0, exp31_f11 = 0, exp31_f10 = 0;
        const v_int lanes = simd::lane_idx<v_int>;
        const v_float zero_v(0.0f);
        for (uint64_t base = 0; base < (1ULL << 32); base += 16) {
            v_uint bits = v_uint(static_cast<uint32_t>(base)) + v_uint(lanes);
            v_float vf = simd::as<v_float>(bits);
            v_uint packed = swr::pixfmt::R11G11B10f::Pack({ zero_v, vf, vf });
            for (int l = 0; l < 16; ++l) {
                uint32_t b = static_cast<uint32_t>(base + l);
                uint32_t p = packed[l];
                uint32_t gr = (p >> 21) & 0x7FFu;
                uint32_t gg = (p >> 10) & 0x7FFu;
                uint32_t gb = p & 0x3FFu;
                if (gr != 0u) r_bleed++;
                if ((gg >> 6) == 31u) exp31_f11++;
                if ((gb >> 5) == 31u) exp31_f10++;
                if (gg != ref_pack_f11(b)) f11_err++;
                if (gb != ref_pack_f10(b)) f10_err++;
            }
        }
        printf("Exhaustive 2^32 float32 check: f11_err=%lu f10_err=%lu r_bleed=%lu exp31_f11=%lu exp31_f10=%lu\n",
               f11_err, f10_err, r_bleed, exp31_f11, exp31_f10);
        if (f11_err || f10_err || r_bleed || exp31_f11 || exp31_f10) failures++;
    }

    // 4. Pinned CPU-0 benchmark (native AVX-512 vs rattle-base scalar FFI vs rattle-opt AVX2 FFI).
    if (do_bench) {
        const size_t N = 1 << 16; // 65536 HDR texels (256x256 texture)
        std::vector<uint32_t> br(N), bg(N), bb(N), out_cpp(N), out_base(N), out_opt(N);
        uint32_t rng = 0x12345678u;
        auto next_f = [&]() {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            return rng;
        };
        for (size_t i = 0; i < N; ++i) {
            br[i] = next_f();
            bg[i] = next_f();
            bb[i] = next_f();
        }
        const int WARMUP = 5, ROUNDS = 30, ITERS = 64;
        auto bench_cpp = [&]() {
            volatile uint32_t sink = 0;
            for (int it = 0; it < ITERS; ++it) {
                for (size_t i = 0; i < N; i += 16) {
                    v_float3 vf = {
                        simd::as<v_float>(simd::load(&br[i])),
                        simd::as<v_float>(simd::load(&bg[i])),
                        simd::as<v_float>(simd::load(&bb[i])),
                    };
                    simd::store(&out_cpp[i], swr::pixfmt::R11G11B10f::Pack(vf));
                }
                sink ^= out_cpp[(it * 13) & (N - 1)];
            }
            (void)sink;
        };
        auto bench_base = [&]() {
            for (int it = 0; it < ITERS; ++it) {
                glimpsw_pack_r11g11b10f_batch_base(br.data(), N, bg.data(), N, bb.data(), N, out_base.data(), N, N);
            }
        };
        auto bench_opt = [&]() {
            for (int it = 0; it < ITERS; ++it) {
                glimpsw_pack_r11g11b10f_batch_opt(br.data(), N, bg.data(), N, bb.data(), N, out_opt.data(), N, N);
            }
        };
        for (int w = 0; w < WARMUP; ++w) { bench_cpp(); bench_base(); bench_opt(); }
        std::vector<double> t_cpp, t_base, t_opt;
        using clk = std::chrono::steady_clock;
        for (int r = 0; r < ROUNDS; ++r) {
            auto a = clk::now(); bench_cpp(); auto b = clk::now();
            t_cpp.push_back(std::chrono::duration<double, std::micro>(b - a).count() / ITERS);
            a = clk::now(); bench_base(); b = clk::now();
            t_base.push_back(std::chrono::duration<double, std::micro>(b - a).count() / ITERS);
            a = clk::now(); bench_opt(); b = clk::now();
            t_opt.push_back(std::chrono::duration<double, std::micro>(b - a).count() / ITERS);
        }
        auto median = [](std::vector<double>& v) {
            std::sort(v.begin(), v.end());
            return v[v.size() / 2];
        };
        double m_cpp = median(t_cpp), m_base = median(t_base), m_opt = median(t_opt);
        printf("Bench N=%zu (30 rounds median, us/call): native_avx512=%.2f rattle_base_scalar=%.2f rattle_opt_avx2=%.2f (opt/base=%.2fx)\n",
               N, m_cpp, m_base, m_opt, m_base / m_opt);
    }

    return failures == 0 ? 0 : 1;
}
