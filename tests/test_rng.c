/* Tests: Random numbers. */
#include "test_util.h"

void test_rng(void) {
    /* Reference output of the PCG32 demo program for seed 42, sequence 54. If this
     * fails, the generator is not portable. */
    static const uint32_t expected[6] = {
        0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu
    };
    sts_rng rng_a;
    sts_rng rng_b;

    sts_rng_seed(&rng_a, 42, 54);
    for (int wau = 0; wau < 6; wau++)
        CHECK(sts_rng_next(&rng_a) == expected[wau]);

    sts_rng_seed(&rng_a, 7, 1);
    sts_rng_seed(&rng_b, 7, 1);
    for (int wau = 0; wau < 100; wau++)
        CHECK_EACH(sts_rng_next(&rng_a) == sts_rng_next(&rng_b));
    CHECK_EACH_DONE();

    int seen[7];
    memset(seen, 0, sizeof seen);
    for (int wau = 0; wau < 1000; wau++) {
        uint32_t value = sts_rng_below(&rng_a, 7);
        CHECK_EACH(value < 7);
        if (value < 7) seen[value] = 1;
    }
    CHECK_EACH_DONE();
    int all_seen = 1;
    for (int wau = 0; wau < 7; wau++)
        if (!seen[wau]) all_seen = 0;
    CHECK(all_seen);
    CHECK(sts_rng_below(&rng_a, 1) == 0);

    /* Past 32 bits: below the bound, and reaching above 32 bits. */
    {
        const uint64_t bound = 0x500000003ull;
        int above_32_bits = 0;

        for (int wau = 0; wau < 1000; wau++) {
            uint64_t value = sts_rng_below64(&rng_a, bound);
            CHECK_EACH(value < bound);
            if (value > 0xFFFFFFFFull) above_32_bits = 1;
        }
        CHECK_EACH_DONE();
        CHECK(above_32_bits);
        CHECK(sts_rng_below64(&rng_a, 1) == 0);
    }

    /* A bound of 0 gives 0, without dividing by it or using up a number. */
    rng_b = rng_a;
    CHECK(sts_rng_below(&rng_a, 0) == 0 && sts_rng_below64(&rng_a, 0) == 0);
    CHECK(sts_rng_next(&rng_a) == sts_rng_next(&rng_b));
}
