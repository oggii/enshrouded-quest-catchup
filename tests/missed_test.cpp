// Plain tests for the missed-pair selection (no framework, runs on the build PC).
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../src/knowledge.h"

static int failures = 0;

#define EXPECT_EQ(actual, expected)                                                                  \
    do {                                                                                             \
        auto a_ = (actual);                                                                          \
        auto e_ = (expected);                                                                        \
        if (a_ != e_) {                                                                              \
            std::printf("FAIL %s:%d  %s == %lld, expected %lld\n", __FILE__, __LINE__, #actual,     \
                        static_cast<long long>(a_), static_cast<long long>(e_));                     \
            ++failures;                                                                              \
        }                                                                                            \
    } while (0)

int main() {
    // pair 0 missed (06 02), pair 1 earned (06 06), pair 2 unset (02 02), pair 3 empty (00 00),
    // pair 4 missed without present bit in byte 1 (06 00), pair 5 only byte 1 (02 06).
    std::vector<uint8_t> pairs = {0x06, 0x02, 0x06, 0x06, 0x02, 0x02, 0x00, 0x00, 0x06, 0x00, 0x02, 0x06};
    auto all = qcu::missed_pairs(pairs, SIZE_MAX);
    EXPECT_EQ(all.size(), size_t{2});
    EXPECT_EQ(all[0], size_t{0});
    EXPECT_EQ(all[1], size_t{4});
    EXPECT_EQ(qcu::missed_pairs(pairs, 1).size(), size_t{1});
    EXPECT_EQ(qcu::missed_pairs({}, 10).size(), size_t{0});
    EXPECT_EQ(qcu::missed_pairs({0x06}, 10).size(), size_t{0});  // odd length: no half pair
    if (failures == 0) {
        std::printf("missed tests passed\n");
        return EXIT_SUCCESS;
    }
    std::printf("%d missed test(s) failed\n", failures);
    return EXIT_FAILURE;
}
