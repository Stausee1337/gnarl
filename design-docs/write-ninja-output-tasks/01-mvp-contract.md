# Task 1: Record the approved Ninja-output MVP contract

## Objective

The MVP contract at `design-docs/mvp-contract.md` is approved and is the
binding specification for Wave 1. This task records that decision for the
downstream implementation tasks; it is not an outstanding approval gate.

## Scope

- Use the contract's supported target and variable matrix.
- Follow its CLI, output-root, and Ninja metadata topology.
- Follow its dependency, configuration, and fixed-toolchain semantics.
- Keep downstream task documents aligned with the approved contract.

## Dependencies

- None. This task must precede implementation tasks.

## Concrete files/components

- `design-docs/write-ninja-output.md` as a reference to the older proposal only;
  it is superseded by the approved MVP contract and is not modified here.
- The approved MVP contract at `design-docs/mvp-contract.md`

## Implementation notes
- The Wave 1 implementation gate is APPROVED. Downstream implementation may
  proceed against the contract. Any change to its decisions requires a
  separately reviewed contract update.

