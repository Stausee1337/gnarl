#include "shared.h"

extern "C" int core_value(void);

int main() {
    return core_value() + shared_value() + c_values() == 12
        && PRIVATE_VALUE == 2 && PUBLIC_VALUE == 3 ? 0 : 1;
}
