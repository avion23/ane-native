#include <ane/ane.h>
#include <math.h>
#include <stdio.h>

// Use a 2x4 matrix and four equal weights to average each row.
static int show_means(int bits, float expected_first, float expected_second) {
    const ane_matmul shape = {.m = 2, .n = 1, .k = 4};
    const float rows[] = {0.0625f, 0.0625f, 0.0625f, 0.0625f,
                          0,       1,       1,       2};
    const float weights[] = {0.25f, 0.25f, 0.25f, 0.25f};
    float means[2];
    ane_session *session = NULL;
    ane_error error;
    size_t lhs, rhs;

    // The binary point is set when opening the session. Both inputs stay FP16.
    if (ane_open_matmul_with_binary_point(&shape, bits, &session, NULL, &error) != ANE_OK ||
        ane_find_tensor(session, ANE_INPUT, "lhs", &lhs, &error) != ANE_OK ||
        ane_find_tensor(session, ANE_INPUT, "rhs", &rhs, &error) != ANE_OK ||
        ane_write(session, lhs, rows, 8, &error) != ANE_OK ||
        ane_write(session, rhs, weights, 4, &error) != ANE_OK ||
        ane_evaluate(session, &error) != ANE_OK ||
        ane_read(session, 0, means, 2, &error) != ANE_OK) {
        fprintf(stderr, "binary point %d: %s\n", bits, error.message);
        ane_close(session, NULL);
        return 1;
    }
    if (ane_close(session, &error) != ANE_OK) {
        fprintf(stderr, "close: %s\n", error.message);
        return 1;
    }
    printf("%2d fractional bits   [%g, %g]\n", bits, means[0], means[1]);
    if (means[0] != expected_first || means[1] != expected_second) {
        fprintf(stderr, "Expected [%g, %g] at %d fractional bits on M4.\n",
                expected_first, expected_second, bits);
        return 1;
    }
    return 0;
}

int main(void) {
    puts("Averaging [0.0625, 0.0625, 0.0625, 0.0625] and [0, 1, 1, 2]");
    puts("Only the number of fractional bits in the ANE accumulator changes.\n");
    puts("Exact row means      [0.0625, 1]");
    // Each product in the first row is 0.0625 * 0.25 = 1/64.
    if (show_means(4, 0, 1) || show_means(6, 0.0625f, 1) || show_means(31, 0.0625f, INFINITY))
        return 1;
    puts("At 4 bits each 1/64 product rounds to zero. At 6 bits both means are exact.");
    puts("At 31 bits the second sum overflows when it reaches 1.");
    return 0;
}
