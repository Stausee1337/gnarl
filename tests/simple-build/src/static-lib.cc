#include "static-lib.h"

#include "../third_party/foo/foo.h"

int static_value() {
  return foo_value();
}
