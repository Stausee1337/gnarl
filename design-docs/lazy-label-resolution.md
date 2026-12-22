# Lazy label resolution architecture

## Current behavior

`Builder::resolve_node_tree` in `modules/gnarl/builder.cc` seeds a FIFO with the
initial `BuildRoot`, then visits every node and immediately calls
`resolve_pointer` for each label field. `resolve_pointer` combines four jobs:
checking initialization, loading/caching the target root, queueing a newly seen
root, and looking up/type-checking/initializing the target node. Consequently,
an external label encountered early in a root can load and resolve before the
rest of that root's labels.

`Label::parse` records `is_local` only for `:name`. Relative paths such as
`sub:name` and absolute paths such as `//dir:name` are nonlocal by that flag.
`target_root()` is normalized, and `same_identity()` compares normalized root
and name but ignores `is_local`. `UniqueLabelList` retains the first spelling
of duplicate identities. Thus use target-root equality, rather than the
syntactic `is_local` flag, if “local” means “resolves within this build root”;
this also handles explicit same-root labels consistently.

## Recommended state machine

Maintain two work queues and a set of roots already queued:

1. **Root-local pass:** Pop each queued root. Walk every config and target label
   field. For a label whose normalized `target_root()` equals the current
   root's `path()`, find the node in that root, check its type, and initialize
   the pointer immediately. Store all other unresolved label slots in a
   deferred-reference queue. Finish this entire pass before processing
   deferred references.
2. **Deferred-reference pass:** For each deferred slot, obtain its target root,
   find and type-check the named node, and initialize the slot. Queue the
   target root once if it has not had a root-local pass yet.
3. Repeat while either queue has work. A cached root can satisfy a pointer
   without another load; the queued-root set prevents cycles from repeating
   root passes. A root's local pointers are therefore all initialized before
   any external pointer sourced from that root is resolved.

The deferred slots can be represented by two typed queues of
`LabelPointer<TargetNode>*` and `LabelPointer<ConfigNode>*`, or a small
type-erased tagged record. Storing slot addresses is safe under the current
ownership model: `Workspace::m_build_root_cache` owns each `BuildRoot` for the
workspace lifetime; roots own nodes through `unique_ptr`, and each root's label
vectors are fully populated by evaluation before it is returned from
`get_or_load_build_root`. Do not retain such addresses beyond the workspace
lifetime or mutate those vectors during resolution.

## Lookup/loading split

Separate `Builder::resolve_pointer` into a root-local operation that takes a
`BuildRoot&` and performs only `get_node`, expected-type validation, and
`LabelPointer::initialize`, plus a deferred operation that first asks
`Workspace::get_or_load_build_root` for the label's target root and then invokes
the root-local operation. Local references bypass workspace lookup/loading.
Keep root discovery/deduplication distinct from “fully resolved” state; the
current `m_resolved_roots` actually means “already queued.”

`Workspace::get_or_load_build_root` in `modules/gnarl/workspace.cc` is the
load/cache boundary. It parses and evaluates `BUILD.gn`, and the cache's
`unique_ptr<BuildRoot>` keeps the root and its owned source file, scope, body,
and nodes alive. Its current evaluation path inserts the root into the cache
even if evaluation set an error; the split should avoid treating a failed,
partially evaluated root as usable work.

## Existing coverage

`tests/gnarl_conversion_tests.cc` covers label parsing, local-vs-relative root
identity, and duplicate-label ordering. `tests/simple-build/BUILD.gn` exercises
local and cross-root dependency syntax as a fixture. There is no current test
that exercises `Builder`'s root queue or resolution order; add focused builder
coverage for local-before-external ordering, remote-root discovery, wrong/missing
node errors, and cycles when implementing the state machine.
