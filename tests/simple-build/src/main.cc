#include "dynamic-lib.h"
#include "static-lib.h"

int main() {
  return static_value() + static_cast<int>(dynamic_value(16.0)) == 47 ? 0 : 1;
}
