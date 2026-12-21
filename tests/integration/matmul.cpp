#include <ane/ane.hpp>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
void insist(bool ok, const char *s) {
    if (!ok)
        throw std::runtime_error(s);
}
void check_transpose_and_operand_reuse(size_t m, size_t rows) {
    constexpr size_t k = 32, n = 48;
    for (int tx : {0, 1})
        for (int ty : {0, 1}) {
            const ane_matmul op{m, n, k, tx, ty};
            auto s = rows ? ane::session::matmul_by_rows(op, rows) : ane::session(op);
            auto a = s.tensor_index(ANE_INPUT, "lhs"), b = s.tensor_index(ANE_INPUT, "rhs");
            std::vector<float> x(m * k), w(k * n), y(m * n);
            for (size_t step = 0; step < 6; ++step) {
                if (!step || step % 2 == 0) {
                    for (size_t i = 0; i < x.size(); ++i)
                        x[i] = float(int((i * 17 + i / 11 + step * 5) % 7) - 3);
                    s.write(a, x.data(), x.size());
                }
                if (!step || step % 2 == 1) {
                    for (size_t i = 0; i < w.size(); ++i)
                        w[i] = float(int((i * 11 + i / 7 + step * 3) % 9) - 4);
                    s.write(b, w.data(), w.size());
                }
                s.evaluate();
                s.read(0, y.data(), y.size());
                for (size_t r = 0; r < m; ++r)
                    for (size_t c = 0; c < n; ++c) {
                        int ref = 0;
                        for (size_t p = 0; p < k; ++p)
                            ref += int(tx ? x[p * m + r] : x[r * k + p]) *
                                   int(ty ? w[c * k + p] : w[p * n + c]);
                        insist(y[r * n + c] == ref, "dynamic matmul numerical mismatch");
                    }
            }
            printf("M/K/N %zu/%zu/%zu, rows/block %zu, transpose %d/%d: %zu exact\n", m, k, n,
                   rows ? rows : m, tx, ty, 6 * m * n);
        }
}
// Issue: transparent in-graph chunking for matmuls exceeding the per-op 2^28 MAC
// limit. Split the rhs along its width and concatenate the partial products.
void check_transpose_and_width_reuse(size_t m, size_t widths) {
    constexpr size_t k = 32, n = 48;
    for (int tx : {0, 1})
        for (int ty : {0, 1}) {
            const ane_matmul op{m, n, k, tx, ty};
            auto s = ane::session::matmul_by_width(op, widths);
            auto a = s.tensor_index(ANE_INPUT, "lhs"), b = s.tensor_index(ANE_INPUT, "rhs");
            std::vector<float> x(m * k), w(k * n), y(m * n);
            for (size_t step = 0; step < 6; ++step) {
                if (!step || step % 2 == 0) {
                    for (size_t i = 0; i < x.size(); ++i)
                        x[i] = float(int((i * 17 + i / 11 + step * 5) % 7) - 3);
                    s.write(a, x.data(), x.size());
                }
                if (!step || step % 2 == 1) {
                    for (size_t i = 0; i < w.size(); ++i)
                        w[i] = float(int((i * 11 + i / 7 + step * 3) % 9) - 4);
                    s.write(b, w.data(), w.size());
                }
                s.evaluate();
                s.read(0, y.data(), y.size());
                for (size_t r = 0; r < m; ++r)
                    for (size_t c = 0; c < n; ++c) {
                        int ref = 0;
                        for (size_t p = 0; p < k; ++p)
                            ref += int(tx ? x[p * m + r] : x[r * k + p]) *
                                   int(ty ? w[c * k + p] : w[p * n + c]);
                        insist(y[r * n + c] == ref, "width-split matmul numerical mismatch");
                    }
            }
            printf("M/K/N %zu/%zu/%zu, widths/block %zu, transpose %d/%d: %zu exact\n", m, k, n,
                   widths ? widths : n, tx, ty, 6 * m * n);
        }
}

// FFN-like shape above the single-op ceiling: 2^29 MACs total, emitted chunks stay
// below 2^28. Reference runs on the CPU in double precision with fp16 output.
void check_wide_partition() {
    constexpr size_t m = 128, k = 4096, n = 1024, widths = 128;
    auto s = ane::session::matmul_by_width({m, n, k, 0, 0}, widths);
    auto a = s.tensor_index(ANE_INPUT, "lhs"), b = s.tensor_index(ANE_INPUT, "rhs");
    std::vector<float> x(m * k), w(k * n), y(m * n);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = float(int(i % 13) - 6) * 0.25f;
    for (size_t i = 0; i < w.size(); ++i)
        w[i] = float(int(i % 7) - 3) * 0.125f;
    s.write(a, x.data(), x.size());
    s.write(b, w.data(), w.size());
    s.evaluate();
    s.read(0, y.data(), y.size());
    double worst = 0;
    for (size_t r = 0; r < m; ++r)
        for (size_t c = 0; c < n; ++c) {
            double ref = 0;
            for (size_t p = 0; p < k; ++p)
                ref += double(x[r * k + p]) * double(w[p * n + c]);
            worst = std::max(worst, std::abs(double(y[r * n + c]) - ref));
        }
    insist(worst < 0.05, "wide partition error beyond fp16 accumulation tolerance");
    printf("wide partition M/K/N %zu/%zu/%zu, widths/block %zu: max error %.4f\n", m, k, n, widths,
           worst);
}

void check_binary_point() {
    constexpr size_t n = 64;
    const ane_matmul op{n, n, n, 0, 0};
    std::vector<float> x(n * n), w(n * n, 0x1p-10f), y(n * n);
    // Alternate products of 2^-13 and 2^-20. At B=4 both vanish, at B>=20 both
    // accumulate exactly. Even at B=31 the largest sum stays below one.
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (i / n) % 2 ? 0x1p-10f : 0x1p-3f;
    auto check = [&](ane::session &s, float even_rows, float odd_rows) {
        s.write(s.tensor_index(ANE_INPUT, "lhs"), x.data(), x.size());
        if (s.count(ANE_INPUT) == 2)
            s.write(s.tensor_index(ANE_INPUT, "rhs"), w.data(), w.size());
        s.evaluate();
        s.read(0, y.data(), y.size());
        for (size_t i = 0; i < y.size(); ++i)
            insist(y[i] == ((i / n) % 2 ? odd_rows : even_rows), "wrong matmul accumulator result");
    };

    // Different settings and partitions must produce independently usable sessions.
    const ane::binary_point point{20};
    ane::session coarse(op, ane::binary_point{ANE_BINARY_POINT_MIN});
    ane::session plain(op, point);
    auto rows = ane::session::matmul_by_rows(op, 32, point);
    auto widths = ane::session::matmul_by_width(op, 32, point);
    check(coarse, 0, 0);
    check(plain, 0x1p-7f, 0x1p-14f);
    check(rows, 0x1p-7f, 0x1p-14f);
    check(widths, 0x1p-7f, 0x1p-14f);

    ane::graph g;
    auto lhs = g.input("lhs", {1, n, n});
    auto rhs = g.constant({1, n, n}, w);
    g.output("product", g.matmul_by_width(lhs, rhs, 32));
    g.set_binary_point(ANE_BINARY_POINT_MAX);
    auto weighted = g.open();
    check(weighted, 0x1p-7f, 0x1p-14f);

    // The exact sum 64 * 16 * 2^-10 = 1 fits FP16 but overflows the B=31 accumulator.
    std::fill(x.begin(), x.end(), 16.f);
    check(plain, 1, 1);
    constexpr float inf = std::numeric_limits<float>::infinity();
    check(weighted, inf, inf);
}

void check_graph() {
    constexpr size_t m = 5, k = 7, n = 4;
    for (bool split : {false, true})
        for (bool tx : {false, true})
            for (bool ty : {false, true}) {
                std::array<float, k * n> weights;
                for (size_t i = 0; i < weights.size(); ++i)
                    weights[i] = (int(i % 9) - 4) * 0.5f;
                auto session = [&] {
                    ane::graph graph;
                    auto x = graph.input("features", {1, tx ? k : m, tx ? m : k});
                    ane::graph g(std::move(graph)); // Existing handles follow the move.
                    auto w = g.constant({1, ty ? n : k, ty ? k : n}, weights);
                    auto b = g.constant({1, 1, n}, {-1, 0, 1, 2});
                    auto scale = g.input("scale", {1, m, 1});
                    auto product =
                        split ? g.matmul_by_rows(x, w, 2, tx, ty) : g.matmul(x, w, tx, ty);
                    auto z = g.mul(scale, g.add(b, product));
                    auto scores = g.relu(z);
                    g.output("scores", scores);
                    g.output("logits",
                             z); // Export an intermediate already used by another operation.
                    auto p = g.build();
                    insist(p.weight_count == 1 && g.shape(z).height == m,
                           "unexpected graph interface");
                    insist((strstr(p.mil, "split_sizes=") != nullptr) == split &&
                               (!split || strstr(p.mil, "([2, 2, 1])")),
                           "unexpected emitted row partition");
                    return g.open();
                }(); // Session must remain valid after the graph and its blob are gone.
                insist(session.count(ANE_INPUT) == 2 && session.count(ANE_OUTPUT) == 2,
                       "wrong graph arity");
                auto input = session.tensor_index(ANE_INPUT, "features"),
                     gain = session.tensor_index(ANE_INPUT, "scale");
                auto out = session.tensor_index(ANE_OUTPUT, "scores"),
                     pre = session.tensor_index(ANE_OUTPUT, "logits");
                std::array<float, m * k> features;
                std::array<float, m * n> scores, logits;
                std::array<float, m> scale{1, -2, 0, -1, 2};
                session.write(gain, scale.data(), scale.size());
                for (int step = 0; step < 3; ++step) {
                    for (size_t i = 0; i < features.size(); ++i)
                        features[i] = int((i * 3 + step) % 11) - 5;
                    session.write(input, features.data(), features.size());
                    session.evaluate();
                    session.read(out, scores.data(), scores.size());
                    session.read(pre, logits.data(), logits.size());
                    for (size_t r = 0; r < m; ++r)
                        for (size_t c = 0; c < n; ++c) {
                            float ref = float(c) - 1;
                            for (size_t p = 0; p < k; ++p)
                                ref += features[tx ? p * m + r : r * k + p] *
                                       weights[ty ? c * k + p : p * n + c];
                            ref *= scale[r];
                            insist(logits[r * n + c] == ref &&
                                       scores[r * n + c] == std::max(0.f, ref),
                                   "weighted graph differs from CPU");
                        }
                }
            }
    ane::graph g;
    auto x = g.input("per_channel", {2, 1, 3});
    const uint16_t bits[] = {0xbc00, 0x4000, 0x4200, 0xc400}; // -1, 2, 3, -4
    auto b = g.constant_f16({1, 4, 1}, bits, 4);
    g.output("combined", g.add(x, b));
    auto s = g.open();
    const float values[] = {1, 2, -3, 4, 5, 6}, biases[] = {-1, 2, 3, -4};
    float combined[24];
    s.write(0, values, 6);
    s.evaluate();
    s.read(0, combined, 24);
    for (size_t c = 0; c < 2; ++c)
        for (size_t r = 0; r < 4; ++r)
            for (size_t w = 0; w < 3; ++w)
                insist(combined[(c * 4 + r) * 3 + w] == values[c * 3 + w] + biases[r],
                       "CHW broadcast mismatch");
}
void check_move_assign_closes_immediately() {
    ane::session a(ane_matmul{4, 4, 4, 0, 0});
    ane::session b(ane_matmul{6, 6, 6, 0, 0});
    a = std::move(b);
    ane::session reopened(ane_matmul{4, 4, 4, 0, 0});
    insist(reopened.count(ANE_INPUT) == 2 && a.count(ANE_INPUT) == 2,
           "move-assigned and reopened sessions must be usable");
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 2 && !strcmp(argv[1], "graph")) {
        check_graph();
        return 0;
    }
    check_transpose_and_operand_reuse(17, 0); // Default, without partitioning.
    check_transpose_and_operand_reuse(17, 4); // Uneven tail.
    check_transpose_and_operand_reuse(17, 8);
    check_transpose_and_operand_reuse(17, 17); // Single block.
    check_transpose_and_operand_reuse(32, 1);  // Maximum number of blocks.
    check_transpose_and_width_reuse(17, 13);   // Uneven tail on the width axis.
    check_transpose_and_width_reuse(5, 48);    // Full width: ordinary graph.
    check_wide_partition();
    check_binary_point();
    // A row request must actually change the graph. The SDK rejects a second open of
    // an identical graph; distinct partitions of the same operator can coexist.
    const ane_matmul identity_check{17, 48, 32, 0, 0};
    {
        ane::session plain(identity_check);
        auto by_four = ane::session::matmul_by_rows(identity_check, 4);
        auto by_eight = ane::session::matmul_by_rows(identity_check, 8);
        try {
            auto same = ane::session::matmul_by_rows(identity_check, identity_check.m);
            throw std::runtime_error("full-height block should produce the ordinary graph");
        } catch (const ane::error &e) {
            insist(e.code == ANE_STAGE, "unexpected failure for identical full-height graph");
        }
    }
    const ane_matmul op{33, 2, 2, 0, 0};
    for (size_t rows : {size_t(0), size_t(1), size_t(34), SIZE_MAX}) {
        ane_session *s = reinterpret_cast<ane_session *>(uintptr_t(1));
        ane_setup_times times{1, 1};
        ane_error error{};
        insist(ane_open_matmul_by_rows(&op, rows, &s, &times, &error) == ANE_ARGUMENT && !s &&
                   !times.compile_ns && !times.load_ns && *error.message,
               "invalid row partition did not reset outputs and return ANE_ARGUMENT");
    }
    for (size_t widths : {size_t(0), size_t(3), SIZE_MAX}) {
        ane_session *s = reinterpret_cast<ane_session *>(uintptr_t(1));
        ane_setup_times times{1, 1};
        ane_error error{};
        insist(ane_open_matmul_by_width(&op, widths, &s, &times, &error) == ANE_ARGUMENT && !s &&
                   !times.compile_ns && !times.load_ns && *error.message,
               "invalid width partition did not reset outputs and return ANE_ARGUMENT");
    }
    check_move_assign_closes_immediately();
    return 0;
} catch (const std::exception &error) {
    std::fprintf(stderr, "matmul: %s\n", error.what());
    return 1;
}
