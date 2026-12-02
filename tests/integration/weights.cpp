#include <ane/ane.hpp>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
void insist(bool ok, const char *s) {
    if (!ok)
        throw std::runtime_error(s);
}

std::vector<uint8_t> make_fp16_blob(const std::vector<float> &values) {
    const size_t payload = values.size() * 2;
    std::vector<uint8_t> blob(128 + payload, 0);
    auto store = [&](size_t offset, auto v) { std::memcpy(blob.data() + offset, &v, sizeof v); };
    store(0, uint32_t(1));
    store(4, uint32_t(2));
    store(64, uint32_t(0xdeadbeef));
    store(68, uint32_t(1)); // FP16
    store(72, uint64_t(payload));
    store(80, uint64_t(128));
    for (size_t i = 0; i < values.size(); ++i)
        store(128 + 2 * i, static_cast<_Float16>(values[i]));
    return blob;
}

void check_multi_file_weights() {
    constexpr char mil[] = R"(program(1.3) {
func main<ios18>(tensor<fp16,[1,16,2,16]> x) {
 tensor<fp16,[1,16,2,16]> wa = const()[name=string("wa"),val=tensor<fp16,[1,16,2,16]>(BLOBFILE(path=string("@model_path/weights/a.bin"),offset=uint64(64)))];
 tensor<fp16,[1,16,1,1]>  wb = const()[name=string("wb"),val=tensor<fp16,[1,16,1,1]>(BLOBFILE(path=string("@model_path/weights/b.bin"),offset=uint64(64)))];
 tensor<fp16,[1,1,2,16]>  wc = const()[name=string("wc"),val=tensor<fp16,[1,1,2,16]>(BLOBFILE(path=string("@model_path/weights/c.bin"),offset=uint64(64)))];
 tensor<fp16,[1,16,2,16]> scaled = mul(x=x,y=wa)[name=string("scaled")];
 tensor<fp16,[1,16,2,16]> biased = add(x=scaled,y=wb)[name=string("biased")];
 tensor<fp16,[1,16,2,16]> y      = sub(x=biased,y=wc)[name=string("out")];
} -> (y); })";

    constexpr size_t C = 16, H = 2, W = 16, N = C * H * W;
    std::vector<float> x(N), wa(N), wb(C), wb_alt(C), wc(H * W);
    for (size_t i = 0; i < N; ++i) {
        x[i] = float(int(i % 9) - 4);            // [-4, 4]
        wa[i] = float(int((i * 5) % 7) - 3);     // [-3, 3]
    }
    for (size_t c = 0; c < C; ++c) {
        wb[c] = float(int(c % 7) - 3) + 0.5f;    // exact half-integers
        wb_alt[c] = float(int((c + 3) % 7) - 3) - 0.5f;
    }
    for (size_t hw = 0; hw < H * W; ++hw)
        wc[hw] = float(int(hw % 5) - 2) + 0.25f; // exact quarter-integers

    auto blob_a = make_fp16_blob(wa);
    auto blob_b = make_fp16_blob(wb);
    auto blob_b_alt = make_fp16_blob(wb_alt);
    auto blob_c = make_fp16_blob(wc);

    const std::array<ane_weight, 3> canonical{{
        {"a.bin", blob_a.data(), blob_a.size()},
        {"b.bin", blob_b.data(), blob_b.size()},
        {"c.bin", blob_c.data(), blob_c.size()},
    }};

    const std::array<std::array<size_t, 3>, 6> orders{{
        {2, 0, 1}, // c.bin, a.bin, b.bin
        {1, 2, 0}, // b.bin, c.bin, a.bin
        {2, 1, 0}, // c.bin, b.bin, a.bin
        {0, 2, 1}, // a.bin, c.bin, b.bin
        {1, 0, 2}, // b.bin, a.bin, c.bin
        {0, 1, 2}, // a.bin, b.bin, c.bin
    }};

    auto verify_run = [&](const std::array<ane_weight, 3> &ws, const std::vector<float> &b_ref) {
        ane_program p{mil, sizeof mil - 1, ws.data(), ws.size()};
        ane::session s(p);
        auto in = s.info(ANE_INPUT, 0), out = s.info(ANE_OUTPUT, 0);
        insist(in.elements == N && out.elements == N, "unexpected multi-file tensor size");
        std::vector<float> y(N);
        s.write(0, x.data(), N);
        s.evaluate();
        s.read(0, y.data(), N);
        for (size_t c = 0; c < C; ++c)
            for (size_t hw = 0; hw < H * W; ++hw) {
                const size_t i = c * (H * W) + hw;
                const float ref = x[i] * wa[i] + b_ref[c] - wc[hw];
                insist(y[i] == ref, "multi-file weight output mismatch");
            }
    };

    for (const auto &ord : orders) {
        std::array<ane_weight, 3> ws{canonical[ord[0]], canonical[ord[1]], canonical[ord[2]]};
        verify_run(ws, wb);
    }

    // Mutating a non-last weight file (b.bin) must change the model identity and evaluated output.
    std::array<ane_weight, 3> updated{{
        {"c.bin", blob_c.data(), blob_c.size()},
        {"b.bin", blob_b_alt.data(), blob_b_alt.size()},
        {"a.bin", blob_a.data(), blob_a.size()},
    }};
    verify_run(updated, wb_alt);

    std::printf("multi-file weights: 6 orders + updated b.bin verified (%zu exact values each)\n",
                N);
}
} // namespace

int main() try {
    check_multi_file_weights();
    return 0;
} catch (const std::exception &error) {
    std::fprintf(stderr, "weights: %s\n", error.what());
    return 1;
}
