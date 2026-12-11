# Security Policy

ZEYQEN is pre-release. There is no supported released version yet.

## Reporting a vulnerability

Use GitHub's private vulnerability reporting on this repository
(Security → Report a vulnerability). Do not open a public issue for a
suspected vulnerability.

Include:

- Affected component or file.
- Steps to reproduce.
- Expected and observed behaviour.
- Impact: file corruption, data loss, privilege, parse crash, or other.

Do not include secrets, cookies, access tokens or full private URLs in a
report. Redact them.

## Scope

Relevant classes of issues include unsafe file placement, journal or
recovery paths that can lose or mix data, parser memory-safety defects,
IPC or Native Messaging trust-boundary mistakes, and updater signature
bypass. General feature requests belong in normal issues.
