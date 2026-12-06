
#ifndef GNARL_WORKSPACE_H_
#define GNARL_WORKSPACE_H_

#include <string>
#include <unordered_map>
#include "gnarl/path_io.h"
#include "gnarl/error.h"

namespace gnarl {

class Scope;

class Workspace final {
public:
    class Context final {
    public:
        Context(Workspace* workspace);
        ~Context();
    };

    struct Options {
        std::string source_dir;
    };

    Workspace(Options options);
    static Workspace* current();

    Scope* globals() const { return m_globals; }
    const Path& source_dir() const { return m_source_dir; }

    const Scope* import_from(PathView path,
                             const Scope* scope,
                             const Span& value_span,
                             const Span& call_span,
                             Error* error);

    std::unique_ptr<Scope> run_file(const SourceFile* file, Error* error);

private:
    Path m_source_dir;

    // contians all global variables
    Scope* m_globals;

    using ImportCache = std::unordered_map<PathView, const Scope*>;
    ImportCache m_import_cache;
};

}


#endif // GNARL_WORKSPACE_H_

