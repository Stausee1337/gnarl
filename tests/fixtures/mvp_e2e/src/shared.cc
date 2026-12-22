#include "values.h"

extern "C" int one_value(void);
extern "C" int two_value(void);

int shared_value(void) {
    return PUBLIC_VALUE + ORDER_A + ORDER_B + ORDER_C;
}

int c_values(void) {
    return one_value() + two_value();
}
