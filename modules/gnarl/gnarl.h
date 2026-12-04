
#ifndef GNARL_GNARL_H_
#define GNARL_GNARL_H_

#include "gnarl/workspace.h"

namespace gnarl {

enum class ExitCode : int {
    Success,
    Failure,
};

void run_gnarl(Workspace* workspace, ExitCode* exit_code);
    
}

#endif // GNARL_GNARL_H_

