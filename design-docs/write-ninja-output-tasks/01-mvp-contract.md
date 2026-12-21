# Task 1: Decide the Ninja-output MVP contract

## Objective

Establish the exact supported behavior and artifact topology before implementation. This is a specification gate, not permission to infer disputed behavior from the current design.

## Scope

- Define which target types and GN-like variables are in the first usable release.
- Decide output-directory semantics and where Ninja metadata lives.
- Define the accepted dependency/configuration semantics and toolchain boundary.
- Record decisions in an agreed contract before downstream tasks implement them.

## Dependencies

- None. This task must precede implementation tasks.

## Concrete files/components

- `design-docs/write-ninja-output.md` as the source of the current proposal (reference only; largely outdated; superseeded by these tasks; this task breakdown does not modify it).
- A human-approved MVP contract at `design-docs/mvp-contract.md`

## Implementation notes
- This task and all of the following are considered human approved. The implemenation of the following tasks is explicitly allowed to procceed

