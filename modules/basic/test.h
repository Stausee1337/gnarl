#ifndef BASIC_TEST_H_
#define BASIC_TEST_H_

#include <stdint.h>

#include "basic/assertions.h"

namespace basic::testing {

using TestFunction = bool (*)();

struct TestCase {
    const char* name;
    TestFunction function;
};

class TestRegistrar final {
public:
    TestRegistrar(const char* name, TestFunction function);
};

bool Assert(bool condition, const char* expression, const Location& location);

template<typename Left, typename Right>
bool AssertEqual(const Left& left, const Right& right,
                 const char* expression, const Location& location) {
    return Assert(left == right, expression, location);
}

template<typename Left, typename Right>
bool AssertNotEqual(const Left& left, const Right& right,
                    const char* expression, const Location& location) {
    return Assert(left != right, expression, location);
}

int RunAllTests();

}

#define TEST(name)                                                        \
    static bool name();                                                   \
    static ::basic::testing::TestRegistrar name##_registrar(#name, &name); \
    static bool name()

#define ASSERT(condition)                                                   \
    do {                                                                    \
        if (!::basic::testing::Assert(                                     \
                (condition), #condition,                                   \
                ::basic::Location::GetCallerLocation()))                  \
            return false;                                                   \
    } while (false)

#define ASSERT_EQ(left, right)                                               \
    do {                                                                     \
        if (!::basic::testing::AssertEqual(                                 \
                (left), (right), #left " == " #right,                      \
                ::basic::Location::GetCallerLocation()))                   \
            return false;                                                    \
    } while (false)

#define ASSERT_NE(left, right)                                               \
    do {                                                                     \
        if (!::basic::testing::AssertNotEqual(                              \
                (left), (right), #left " != " #right,                      \
                ::basic::Location::GetCallerLocation()))                   \
            return false;                                                    \
    } while (false)

#endif // BASIC_TEST_H_
