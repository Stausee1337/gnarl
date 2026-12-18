
#ifndef GNARL_WORKSPACE_H_
#define GNARL_WORKSPACE_H_

#include <memory>
#include <string>
#include <unordered_map>
#include "gnarl/nodes.h"
#include "gnarl/path_io.h"
#include "gnarl/error.h"
#include "gnarl/source_file.h"

namespace gnarl {

class Scope;
class BuildRoot;

struct EvaluatedSourceFile {
    std::unique_ptr<SourceFile> file;
    std::unique_ptr<Scope> scope;
    std::unique_ptr<BaseNode> body;
};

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

    std::unique_ptr<BuildRoot> create_build_root(PathView path, Error* error);
    const Scope* import_from(const Scope* scope, PathView path, Error* error);

    Scope& globals() const { return *m_globals.get(); }
    const Path& source_dir() const { return m_source_dir; }

    std::unique_ptr<SourceFile> load_source_file(SourceFile::Origin origin, PathView path, Error* error);

private:
    Workspace(Options options);

    bool initialize(Error* error);

    Path m_source_dir;

    // contians all global variables
    std::unique_ptr<Scope> m_globals;
    std::unique_ptr<SourceFile> m_initialization_file;
    std::unique_ptr<BaseNode> m_initialization_body;
    std::unordered_map<Path, EvaluatedSourceFile, PathHash, PathEq> m_import_cache;
};

}


#endif // GNARL_WORKSPACE_H_

