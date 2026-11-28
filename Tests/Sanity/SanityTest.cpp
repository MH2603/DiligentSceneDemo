// Keeps the DemoTests target buildable before any real test exists.
#include <gtest/gtest.h>

TEST(Sanity, TestFrameworkRuns)
{
    EXPECT_EQ(2 + 2, 4);
}
