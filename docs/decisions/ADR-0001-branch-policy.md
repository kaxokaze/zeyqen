# ADR-0001 — Branch and commit policy

- **Date:** 2026-12-12
- **Status:** approved
- **Supersedes:** none

## Context

The project starts from an almost empty remote repository. Document 13
(Engineering Standards and CI) requires a protected `main`, short-lived
branches and one task per branch. CI does not exist yet, so the
protection and pull-request flow cannot be enforced mechanically at
this milestone.

The remote repository also uses the SHA-256 object format.
`git init` must use `--object-format=sha256` (or the repository must be
cloned) before fetching, otherwise git fails with a mismatched-algorithm
error.

## Options considered

1. Commit directly to `main` until CI exists.
2. Branch for every task, but allow a documented local merge into
   `main` before CI exists.
3. Branch for every task and never merge without a remote pull
   request.

## Decision

Use option 2.

- `main` is the trunk and is protected once the first CI workflow is
  active.
- Work happens on short-lived branches named
  `<type>/<task-id>-<slug>`, for example
  `chore/m0-01-repository-baseline`.
- One task or one related fix per branch.
- Until CI exists, the branch may be merged locally into `main` with a
  documented exception in the task report. After CI exists, changes
  reach `main` only through a pull request with a passing pipeline.
- Commit messages use a stable form such as
  `feat(engine): add range probe` or `fix(writer): isolate flush work`.
- No force-push and no history rewrite on `main`.

## Consequences

- History stays linear in intent even while the team is one person.
- The transition to enforced PR flow is a CI milestone task, not a
  policy rewrite.
- Contributors must clone the SHA-256 repository or initialise with the
  matching object format.

## Tests / evidence

- `git rev-parse --show-object-format` reports `sha256`.
- `git log --oneline -1` on `main` matches the remote head at
  bootstrap time (`b1e7ec0`).
