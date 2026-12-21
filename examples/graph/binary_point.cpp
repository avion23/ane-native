#include <ane/ane.hpp>
#include <array>
#include <cstdio>
#include <limits>

using means = std::array<float, 2>;

static means row_means(int bits) {
    ane::graph g;
    g.set_binary_point(bits); // Applies to both rows. Inputs and outputs stay FP16.

    // Average each row using four equal weights. Split the two rows into separate blocks.
    const auto rows = g.input("rows", {1, 2, 4});
    const auto weights = g.constant({1, 4, 1}, {0.25f, 0.25f, 0.25f, 0.25f});
    g.output("means", g.matmul_by_rows(rows, weights, 1));
    auto session = g.open();

    const std::array<float, 8> values{0.0625f, 0.0625f, 0.0625f, 0.0625f,
                                      0,       1,       1,       2};
    means result;
    session.write(session.tensor_index(ANE_INPUT, "rows"), values.data(), values.size());
    session.evaluate();
    session.read(session.tensor_index(ANE_OUTPUT, "means"), result.data(), result.size());
    std::printf("%2d fractional bits   [%g, %g]\n", bits, result[0], result[1]);
    return result;
}

int main() try {
    std::puts("Averaging [0.0625, 0.0625, 0.0625, 0.0625] and [0, 1, 1, 2]");
    std::puts("Only the number of fractional bits in the ANE accumulator changes.\n");
    std::puts("Exact row means      [0.0625, 1]");
    // Each product in the first row is 0.0625 * 0.25 = 1/64.
    const auto coarse = row_means(4);
    const auto exact = row_means(6);
    const auto fine = row_means(31);
    constexpr float inf = std::numeric_limits<float>::infinity();
    if (coarse != means{0, 1} || exact != means{0.0625f, 1} || fine != means{0.0625f, inf}) {
        std::fprintf(stderr, "Row means differ from the expected M4 results.\n");
        return 1;
    }
    std::puts("At 4 bits each 1/64 product rounds to zero. At 6 bits both means are exact.");
    std::puts("At 31 bits the second sum overflows when it reaches 1.");
    return 0;
} catch (const ane::error &error) {
    std::fprintf(stderr, "binary point: %s\n", error.what());
    return 1;
}
