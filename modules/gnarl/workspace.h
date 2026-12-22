
#ifndef GNARL_WORKSPACE_H_
#define GNARL_WORKSPACE_H_

#include <memory>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include "gnarl/nodes.h"
#include "gnarl/logical_path.h"
#include "gnarl/path_access.h"
#include "gnarl/error.h"
#include "gnarl/source_file.h"

namespace gnarl {

class Scope;
class BuildRoot;

struct BuildConfig {
    std::filesystem::path root_build_dir;
    std::filesystem::path root_out_dir;
    std::filesystem::path root_gen_dir;
};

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
        BuildConfig build_config{};
    };

    static Workspace* create(Options options);
    static void destroy(Workspace* workspace);
    static Workspace* current();

    BuildRoot* get_or_load_build_root(PathView path, Error* error) {
        return get_or_load_build_root(path, Span(), error);
    }

    BuildRoot* get_or_load_build_root(PathView path, Span origin, Error* error);
    const auto& build_roots() const { return m_build_root_cache; }
    const Scope* import_from(const Scope* scope, PathView path, Span origin, Error* error);
    void record_input_file(PathView path);

    Scope& globals() const { return *m_globals.get(); }
    const std::filesystem::path& source_dir() const { return m_source_dir; }
    const PathAccess& path_access() const { return m_path_access; }
    const BuildConfig& build_config() const { return m_build_config; }
    const std::set<std::string>& input_files() const { return m_input_files; }

private:
    Workspace(Options options);

    std::filesystem::path m_source_dir;
    PathAccess m_path_access;
    BuildConfig m_build_config;

    // contians all global variables
    std::unique_ptr<Scope> m_globals;
    std::unordered_map<Path, std::unique_ptr<BuildRoot>, PathHash, PathEq> m_build_root_cache;
    std::unordered_map<Path, EvaluatedSourceFile, PathHash, PathEq> m_import_cache;
    std::set<std::string> m_input_files;
};

}


#endif // GNARL_WORKSPACE_H_

