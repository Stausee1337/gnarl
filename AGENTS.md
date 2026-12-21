
## Setup
 - use `build/gen.py` to gnererat ninja build files
 - run `ninja -C out gnarl` to build the gnarl executable
 - run `ninja -C out tests` to build and run tests
 - resources on how tests work include:
   - `tests/basic_tests.cc`
   - `basic/test.cc` and `basic/test.h`
   - `build/gen.py`

## Code Style
 - minimize code complexity, especially useless checking like the presence of `Workspace::current()`
 or things that cause resasonalbe downstream errors
 - avoid liberal use of closures, use them only in the case of highly local state, choose classes or
   structs for more complex state
 - Import even local header files with the full module relative path, e.g. `#include
   "module/gnarl/file.h"` instead of `#include "file.h"`.
 - Implement methods of a class defined in a header file in the corresponding `.cc` file, not in
   some other `.cc` file, unless there is a good reason like in the case of `evaluate.cc`
 - Functions, methods, fields and file names should use snake_case while type names should use 
   PascalCase going forward
 - The line width should be 100 characters. Lines should only be broken in case they exceed that threshold

