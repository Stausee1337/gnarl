
#ifndef GNARL_WORKSPACE_H_
#define GNARL_WORKSPACE_H_

#include <string>
#include <unordered_map>
#include "gnarl/path_io.h"
#include "gnarl/error.h"

namespace gnarl {

class Scope;
class BuildRoot;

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

    static Workspace* create(Options options, Error* error);
    static void destroy(Workspace* workspace);
    static Workspace* current();

    Scope& globals() const { return *m_globals.get(); }
    const Path& source_dir() const { return m_source_dir; }

    const SourceFile* get_or_load_source_file(SourceFile::Origin origin, PathView path, Error* error);

private:
    Workspace(Options options);

    Path m_source_dir;

    // contians all global variables
    std::unique_ptr<Scope> m_globals;
    std::unique_ptr<BuildRoot> m_initialization_root = nullptr;
    std::unordered_map<Path, std::unique_ptr<SourceFile>, PathHash, PathEq> m_source_file_cache;
};

}


#endif // GNARL_WORKSPACE_H_

