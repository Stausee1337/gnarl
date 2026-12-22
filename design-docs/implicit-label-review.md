# Implicit label identity review

## Scope and identity contract

This review treats a label's identity as the pair **(normalized target root,
node name)**, unique within a `Workspace` lifetime. In `Label`, those are
`target_root()` and `name()`; `same_identity()` intentionally ignores
`spelling()`, `span()`, and `is_local()` ([`label.h:26-36`](../modules/gnarl/label.h#L26-L36)).
`Label::parse` resolves and normalizes the root while retaining the user's
spelling ([`label.cc:65-124`](../modules/gnarl/label.cc#L65-L124)).
Accordingly, source spelling and source location are reference/diagnostic
metadata, not identity components.

## Findings, prioritized

### 1. Medium — `DependencyNode` maintains a second, denormalized label model

[`build_nodes.h:19-26`](../modules/gnarl/build_nodes.h#L19-L26) defines
`NodeIdentity` as separate `build_root`, `name`, and `canonical_label` fields.
[`build_nodes.h:45-65`](../modules/gnarl/build_nodes.h#L45-L65) also stores the
name in `DependencyNode::m_label`, copies it into `NodeIdentity::name`, and
formats a third representation as `canonical_label`. `parse_config_node` and
`parse_target_node` supply the name and current root separately
([`build_nodes.cc:76-83`](../modules/gnarl/build_nodes.cc#L76-L83),
[`build_nodes.cc:113-120`](../modules/gnarl/build_nodes.cc#L113-L120)).
Meanwhile, `DependencyNode::label()` returns only the short name, not a fully
qualified label.

This is a confirmed representation duplication, not an observed resolution
failure: the fields are currently initialized together and exposed read-only.
Nevertheless, identity consumers can select either the short name, root/name
pair, or cached canonical string, and the code must keep these synchronized.
The duplication already requires a formatting special case for the source root
(`//`) in the constructor.

**Boundary recommendation:** make the node's identity a `Label` (or a
label-valued member of a narrowly defined node-identity type), constructed by
a declaration-specific factory from the build-root path and declaration name.
Derive the short name and formatted canonical label from that identity rather
than storing them again. Keep target-kind/toolchain data separate from label
identity. Do not construct declaration identities by reusing a parsed
dependency's textual spelling or `is_local` flag: those describe how a
reference was written, not the declaration's identity. Preserve the node
declaration span for diagnostics, either alongside the identity or as its
origin, without replacing reference spans.

### 2. Low — Internal lookups and traversal sets use canonical strings as identity

`EffectiveConfigPlan::find` compares canonical-label strings even though each
entry retains its `TargetNode*` ([`effective_configs.cc:112-119`](../modules/gnarl/effective_configs.cc#L112-L119)).
Its config and dependency traversal sets also use strings copied from
`canonical_label` ([`effective_configs.cc:165-170`](../modules/gnarl/effective_configs.cc#L165-L170),
[`effective_configs.cc:209-215`](../modules/gnarl/effective_configs.cc#L209-L215)).
Likewise, typed-plan construction joins mapped outputs to graph nodes through
`std::string` keys ([`link_plan.cc:37-54`](../modules/gnarl/link_plan.cc#L37-L54)),
although each `MappedTargetOutputs` retains its target pointer
([`target_output.h:20-27`](../modules/gnarl/target_output.h#L20-L27)).

These are valid keys under the current identity contract and do not show a
current collision. They are nevertheless additional identity representations
inside a graph whose nodes have stable, workspace-owned addresses. Using node
pointers for workspace-local traversal/indexing, or a `Label` identity key if
cross-object identity is required, would avoid coupling these algorithms to a
formatted string.

**Boundary recommendation:** consider changing only internal lookup and
visited-set keys when consolidating node identity. Keep canonical strings in
materialized/value-only outputs such as `PlannedTarget` and
`PlannedTargetDependency` ([`link_plan.h:15-28`](../modules/gnarl/link_plan.h#L15-L28)):
those plans intentionally carry label values without depending on live graph
objects. `MappedTargetOutputs::canonical_label` is also currently used as the
join key; it can remain at that boundary if needed, even if the internal join
uses the target pointer.

### 3. Low — Target-output validation reconstructs immutable identity fields

`map_target_outputs` recomputes a canonical string from `NodeIdentity` and
checks it against the separately stored string. It also checks
`identity.name == target->label()` ([`target_output.cc:210-224`](../modules/gnarl/target_output.cc#L210-L224)).
The identity is constructed inside `DependencyNode` and exposed only through a
const reference ([`build_nodes.h:46-65`](../modules/gnarl/build_nodes.h#L46-L65)),
so these checks repeat invariants established by the constructor rather than
validating untrusted input. This is coupled to finding 1: a single identity
value removes the internal opportunity for these fields to disagree.

**Boundary recommendation:** after identity is modeled once, remove checks
that merely compare its derived fields to one another. Retain the substantive
checks in this block: `valid_target_name` constrains output names, and
`build_root_relative_path` verifies that the root is normalized and safe for
output mapping ([`target_output.cc:31-59`](../modules/gnarl/target_output.cc#L31-L59)).
The toolchain check is currently a fixed-MVP guard, not a general label
uniqueness check.

## Intentional representations and checks

- **Per-root declarations are still required to be unique.** `BuildRoot` keys
  nodes by their short names and rejects a repeated name
  ([`build_root.h:16-28`](../modules/gnarl/build_root.h#L16-L28)). This is not
  redundant with workspace-wide label identity: it rejects two declarations
  with the same identity in one root, while allowing the same short name in
  different roots. Keep the local map and duplicate-declaration diagnostic.
- **Repeated references within one list are a separate constraint.**
  `UniqueLabelList` uses `Label::same_identity` to reject aliases that resolve
  to the same target ([`label_pointer.h:36-68`](../modules/gnarl/label_pointer.h#L36-L68),
  [`conversions.h:128-149`](../modules/gnarl/conversions.h#L128-L149)).
  Workspace-unique identities do not imply that one dependency/config list
  should contain no repeated identity, so this check should remain.
- **Workspace root caching is path caching, not a competing label registry.**
  `get_or_load_build_root` resolves the logical root before looking it up in
  `m_build_root_cache` ([`workspace.cc:120-136`](../modules/gnarl/workspace.cc#L120-L136));
  the cache owns one `BuildRoot` per normalized path
  ([`workspace.h:68-76`](../modules/gnarl/workspace.h#L68-L76)). A root's own
  path and the path component in a node identity serve different lookup and
  ownership roles. The builder's `queued_roots` set similarly prevents
  reprocessing roots; it is not a redundant node-label uniqueness check
  ([`builder.cc:174-215`](../modules/gnarl/builder.cc#L174-L215)).
- **Reference spelling and canonical identity must stay distinct.** Duplicate
  diagnostics use the incoming `Label::spelling()` and span, while equality
  ignores spelling and local-vs-explicit syntax
  ([`conversions.h:141-146`](../modules/gnarl/conversions.h#L141-L146),
  [`label.h:26-36`](../modules/gnarl/label.h#L26-L36)). Tests confirm that
  normalized aliases and local/explicit same-root forms compare as one
  identity while reporting the later spelling
  ([`gnarl_conversion_tests.cc:319-368`](../tests/gnarl_conversion_tests.cc#L319-L368)).
  Keep the original label on `LabelPointer`: it supplies the unresolved
  target root and source-aware diagnostics even after the pointer is
  initialized ([`label_pointer.h:12-34`](../modules/gnarl/label_pointer.h#L12-L34),
  [`builder.cc:90-103`](../modules/gnarl/builder.cc#L90-L103)).
- **Toolchain is currently a constrained extension point.** `NodeIdentity`
  contains a toolchain field, but its canonical label is built from root and
  name only; output mapping currently accepts only the fixed `"mvp"` value
  ([`build_nodes.h:19-25`](../modules/gnarl/build_nodes.h#L19-L25),
  [`target_output.cc:216-219`](../modules/gnarl/target_output.cc#L216-L219)).
  This is not a present collision with one supported toolchain. If multiple
  toolchains become supported, decide explicitly whether they extend label
  identity or form a separate target-variant identity; do not silently assume
  the current canonical string distinguishes them.

## Refactoring boundary summary

Consolidate the **node declaration identity** first, while keeping parsed
reference metadata (`spelling`, `span`, `is_local`) attached to references.
Then update graph-local equality/indexing to use node identity or stable node
references, leaving canonical strings at value-only planning and diagnostic
boundaries. Retain per-root duplicate declarations, per-list duplicate
references, normalized-root caching, source-aware diagnostics, and output
path/name validation. The reviewed checks do not establish that workspace
uniqueness should replace any of those independent constraints.
