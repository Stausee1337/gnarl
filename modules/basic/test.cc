#include "basic/test.h"

#include <stdio.h>

#include <vector>

namespace basic::testing {
namespace {

std::vector<TestCase>& Registry() {
    static std::vector<TestCase> tests;
    return tests;
}

}

TestRegistrar::TestRegistrar(const char* name, TestFunction function) {
    Registry().push_back({name, function});
}

bool Assert(bool condition, const char* expression, const Location& location) {
    if (condition)
        return true;

    fprintf(stderr, "%s:%u: %s: assertion failed: %s\n",
            location.filename, location.lineno, location.function_name,
            expression);
    return false;
}

int RunAllTests() {
    uint32_t passed = 0;
    uint32_t failed = 0;

    for (const TestCase& test : Registry()) {
        fprintf(stdout, "[ RUN      ] %s\n", test.name);
        if (test.function()) {
            fprintf(stdout, "[       OK ] %s\n", test.name);
            ++passed;
        } else {
            fprintf(stdout, "[  FAILED  ] %s\n", test.name);
            ++failed;
        }
    }

    fprintf(stdout, "[==========] %u tests ran, %u passed, %u failed\n",
            passed + failed, passed, failed);
    return failed == 0 && passed != 0 ? 0 : 1;
}

}
