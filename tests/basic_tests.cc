#include "basic/test.h"

TEST(Assertions) {
    ASSERT(true);
    ASSERT_EQ(2 + 2, 4);
    ASSERT_NE(2, 3);
    return true;
}
