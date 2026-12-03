#include <ane/ane.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
constexpr size_t channels = 2, height = 3, width = 8, elements = channels * height * width;
constexpr ane_shape shape{channels, height, width};

void insist(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

// Accumulating with std::max would silently drop a NaN error (every
// comparison with NaN is false), so an all-NaN output would pass the checks
// below. Reject non-finite values before accumulating instead.
double checked_error(double actual, double expected) {
    insist(std::isfinite(actual) && std::isfinite(expected),
           "operator produced a non-finite output");
    return std::fabs(actual - expected);
}

std::vector<float> input_values() {
    std::vector<float> values(elements);
    for (size_t i = 0; i < elements; ++i)
        values[i] = float(int((i * 17) % elements)) / 16.0f - 1.5f;
    return values;
}

std::vector<float> fp16_values(const std::vector<float> &values) {
    std::vector<float> rounded(values.size());
    for (size_t i = 0; i < values.size(); ++i)
        rounded[i] = float(static_cast<_Float16>(values[i]));
    return rounded;
}

size_t offset(size_t c, size_t h, size_t w) {
    return (c * height + h) * width + w;
}

template <class Op, class Reference>
void check_unary(const char *name, Op op, Reference reference, double tolerance) {
    ane::graph graph;
    const auto x = graph.input("x", shape);
    graph.output("y", op(graph, x));
    auto session = graph.open();
    const auto input = input_values();
    const auto rounded = fp16_values(input);
    std::vector<float> output(elements);
    session.write(session.tensor_index(ANE_INPUT, "x"), input.data(), input.size());
    session.evaluate();
    session.read(session.tensor_index(ANE_OUTPUT, "y"), output.data(), output.size());
    double max_error = 0;
    for (size_t i = 0; i < elements; ++i) {
        const double expected = reference(rounded[i]);
        max_error = std::max(max_error, checked_error(output[i], expected));
    }
    std::printf("%s: max_abs_err=%.6g tolerance=%.6g\n", name, max_error, tolerance);
    insist(max_error <= tolerance, "unary operator differs from CPU reference");
}

void check_activations() {
    check_unary(
        "tanh", [](ane::graph &graph, ane_value x) { return graph.tanh(x); },
        [](double x) { return std::tanh(x); }, 0.002);
    check_unary(
        "sigmoid", [](ane::graph &graph, ane_value x) { return graph.sigmoid(x); },
        [](double x) { return 1.0 / (1.0 + std::exp(-x)); }, 0.005);
    check_unary(
        "gelu", [](ane::graph &graph, ane_value x) { return graph.gelu(x); },
        [](double x) { return 0.5 * x * (1.0 + std::erf(x / std::sqrt(2.0))); }, 0.008);
}

void check_softmax() {
    ane::graph graph;
    const auto x = graph.input("x", shape);
    const auto by_channel = graph.softmax(x, 0);
    const auto by_height = graph.softmax(x, 1);
    const auto by_width = graph.softmax(x, 2);
    graph.output("softmax_channel", by_channel);
    graph.output("softmax_height", by_height);
    graph.output("softmax_width", by_width);
    auto session = graph.open();
    const auto input = input_values();
    const auto rounded = fp16_values(input);
    session.write(session.tensor_index(ANE_INPUT, "x"), input.data(), input.size());
    session.evaluate();

    constexpr double tolerance = 0.003;
    const char *names[] = {"softmax_channel", "softmax_height", "softmax_width"};
    for (int axis = 0; axis < 3; ++axis) {
        std::vector<float> output(elements);
        session.read(session.tensor_index(ANE_OUTPUT, names[axis]), output.data(), output.size());
        double max_error = 0;
        for (size_t c = 0; c < channels; ++c)
            for (size_t h = 0; h < height; ++h)
                for (size_t w = 0; w < width; ++w) {
                    if ((axis == 0 && c != 0) || (axis == 1 && h != 0) || (axis == 2 && w != 0))
                        continue;
                    double largest = -INFINITY;
                    const size_t count = axis == 0 ? channels : axis == 1 ? height : width;
                    for (size_t i = 0; i < count; ++i) {
                        const size_t cc = axis == 0 ? i : c, hh = axis == 1 ? i : h,
                                     ww = axis == 2 ? i : w;
                        largest = std::max(largest, double(rounded[offset(cc, hh, ww)]));
                    }
                    double denominator = 0;
                    for (size_t i = 0; i < count; ++i) {
                        const size_t cc = axis == 0 ? i : c, hh = axis == 1 ? i : h,
                                     ww = axis == 2 ? i : w;
                        denominator += std::exp(rounded[offset(cc, hh, ww)] - largest);
                    }
                    for (size_t i = 0; i < count; ++i) {
                        const size_t cc = axis == 0 ? i : c, hh = axis == 1 ? i : h,
                                     ww = axis == 2 ? i : w;
                        const double expected = std::exp(rounded[offset(cc, hh, ww)] - largest) /
                                                denominator;
                        max_error = std::max(max_error,
                                             checked_error(output[offset(cc, hh, ww)], expected));
                    }
                }
        std::printf("softmax axis %d: max_abs_err=%.6g tolerance=%.6g\n", axis, max_error,
                    tolerance);
        insist(max_error <= tolerance, "softmax differs from CPU reference");
    }
}

void check_transpose() {
    struct permutation {
        const char *name;
        int axis[3];
    };
    const permutation cases[] = {
        {"transpose_hw", {0, 2, 1}},
        {"transpose_cw", {2, 1, 0}},
        {"transpose_rotate", {2, 0, 1}},
    };
    ane::graph graph;
    const auto x = graph.input("x", shape);
    for (const auto &test : cases) {
        const auto y = graph.transpose(x, test.axis[0], test.axis[1], test.axis[2]);
        graph.output(test.name, y);
    }
    auto session = graph.open();
    const auto input = input_values();
    const auto rounded = fp16_values(input);
    session.write(session.tensor_index(ANE_INPUT, "x"), input.data(), input.size());
    session.evaluate();

    constexpr double tolerance = 0.0;
    const size_t input_extent[] = {channels, height, width};
    for (const auto &test : cases) {
        const size_t output_extent[] = {input_extent[test.axis[0]], input_extent[test.axis[1]],
                                        input_extent[test.axis[2]]};
        const size_t count = output_extent[0] * output_extent[1] * output_extent[2];
        std::vector<float> output(count);
        session.read(session.tensor_index(ANE_OUTPUT, test.name), output.data(), output.size());
        double max_error = 0;
        for (size_t oc = 0; oc < output_extent[0]; ++oc)
            for (size_t oh = 0; oh < output_extent[1]; ++oh)
                for (size_t ow = 0; ow < output_extent[2]; ++ow) {
                    size_t coordinate[3] = {};
                    coordinate[test.axis[0]] = oc;
                    coordinate[test.axis[1]] = oh;
                    coordinate[test.axis[2]] = ow;
                    const double expected = rounded[offset(coordinate[0], coordinate[1],
                                                           coordinate[2])];
                    const size_t actual_index = (oc * output_extent[1] + oh) * output_extent[2] + ow;
                    max_error = std::max(max_error, checked_error(output[actual_index], expected));
                }
        std::printf("%s: max_abs_err=%.6g tolerance=%.6g\n", test.name, max_error, tolerance);
        insist(max_error <= tolerance, "transpose differs from CPU reference");
    }
}

void check_reduce_mean() {
    struct reduction {
        const char *name;
        int flags[3];
    };
    const reduction cases[] = {
        {"mean_width", {0, 0, 1}},
        {"mean_channel", {1, 0, 0}},
        {"mean_height_width", {0, 1, 1}},
        {"mean_all", {1, 1, 1}},
    };
    ane::graph graph;
    const auto x = graph.input("x", shape);
    for (const auto &test : cases) {
        const auto y = graph.reduce_mean(x, test.flags[0], test.flags[1], test.flags[2]);
        graph.output(test.name, y);
    }
    auto session = graph.open();
    const auto input = input_values();
    const auto rounded = fp16_values(input);
    session.write(session.tensor_index(ANE_INPUT, "x"), input.data(), input.size());
    session.evaluate();

    constexpr double tolerance = 0.003;
    for (const auto &test : cases) {
        const size_t output_extent[] = {test.flags[0] ? 1 : channels, test.flags[1] ? 1 : height,
                                        test.flags[2] ? 1 : width};
        const size_t count = output_extent[0] * output_extent[1] * output_extent[2];
        std::vector<float> output(count);
        session.read(session.tensor_index(ANE_OUTPUT, test.name), output.data(), output.size());
        double max_error = 0;
        for (size_t oc = 0; oc < output_extent[0]; ++oc)
            for (size_t oh = 0; oh < output_extent[1]; ++oh)
                for (size_t ow = 0; ow < output_extent[2]; ++ow) {
                    double sum = 0;
                    size_t terms = 0;
                    for (size_t ic = 0; ic < channels; ++ic)
                        for (size_t ih = 0; ih < height; ++ih)
                            for (size_t iw = 0; iw < width; ++iw) {
                                if ((!test.flags[0] && ic != oc) || (!test.flags[1] && ih != oh) ||
                                    (!test.flags[2] && iw != ow))
                                    continue;
                                sum += rounded[offset(ic, ih, iw)];
                                ++terms;
                            }
                    const size_t actual_index = (oc * output_extent[1] + oh) * output_extent[2] + ow;
                    max_error = std::max(max_error, checked_error(output[actual_index], sum / terms));
                }
        std::printf("%s: max_abs_err=%.6g tolerance=%.6g\n", test.name, max_error, tolerance);
        insist(max_error <= tolerance, "reduce_mean differs from CPU reference");
    }
}
} // namespace

int main() try {
    check_activations();
    check_softmax();
    check_transpose();
    check_reduce_mean();
    return 0;
} catch (const std::exception &error) {
    std::fprintf(stderr, "operators: %s\n", error.what());
    return 1;
}
