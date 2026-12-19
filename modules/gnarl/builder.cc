#include "gnarl/builder.h"
#include "gnarl/workspace.h"

namespace gnarl {

std::optional<Builder> Builder::initialize(Error* error) {
    Path gnarlfile = normalize("//.gnarl");
    if (!pathexists(gnarlfile)) {
        *error = Error(Span(), "Missing .gnarl file in source directory", "Please create a .gnarl file in the source directory");
        return std::nullopt;
    }

    std::unique_ptr<SourceFile> source_file = SourceFile::load(SourceFile::Other, gnarlfile, error);
    if (error->has_error())
        return std::nullopt;
    DCHECK(source_file);

    std::unique_ptr<BaseNode> body = source_file->parse(error);
    if (error->has_error())
        return std::nullopt;

    Scope& globals = Workspace::current()->globals();
    std::unique_ptr<Scope> owned_scope = std::make_unique<Scope>(globals , *source_file.get(), nullptr);

    body->evaluate(owned_scope.get(), error);
    if (error->has_error())
        return std::nullopt;

    owned_scope->merge_into(globals, Scope::MergeOptions{}, Span(), error);

    return Builder(std::move(source_file), std::move(body));
}

}
