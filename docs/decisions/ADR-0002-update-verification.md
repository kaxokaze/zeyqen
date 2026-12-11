# ADR-0002 — Update manifest verification

- **Date:** 2026-12-12
- **Status:** approved (dependency pending)
- **Supersedes:** none

## Context

The updater must never accept unsigned, wrong-key, older or hash-mismatched
content (document 19, stable release blockers). Amendment A7 fixes the
algorithm as Ed25519 through an audited library; Authenticode is a separate
Windows publisher signature.

The Windows SDK installed on this machine exposes no Ed25519 algorithm in
`bcrypt.h`, and the project has no approved crypto dependency yet. Writing a
local Ed25519 implementation would violate the "audited library" rule.

## Decision

- The manifest is JSON with: `version` (monotonic, semantic), `sha256` of the
  installer payload, `url`, `published_at`, and `signature` (base64 Ed25519
  over the canonical manifest bytes).
- Verification order is fixed: parse and bound manifest -> signature over the
  canonical bytes -> monotonic version check -> SHA-256 of the downloaded
  payload -> stage -> apply on next start.
- Signature verification is **blocked** until an audited Ed25519 library is
  approved (libsodium or equivalent). Until then the updater is not shipped;
  no unsigned path exists.
- Version and hash checks will be implemented and tested independently of the
  signature so the remaining dependency is isolated.

## Consequences

- No updater binary in v1.0 until the dependency decision is made.
- The installer and release process can still be built and signed manually.

## Owner decision needed

Approve an Ed25519 dependency (libsodium via vcpkg or a reviewed static
vendor drop).
