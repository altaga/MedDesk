# Security policy

MedDesk handles data from medical instruments, so security reports are taken seriously.

## Reporting a vulnerability

Do not open a public issue for a security problem. Contact the maintainers privately through the repository's
security advisory feature (GitHub: *Security* → *Report a vulnerability*). Include the affected component, steps to
reproduce, and the impact you observed.

## Scope rules for contributors

- Never commit patient data, credentials, tokens, private keys or device addresses from real sites.
- Network-facing code (adapters, gateway) validates every input and enforces size limits.
- The gateway follows authentication, per-object authorization and rate-limit requirements before any route is exposed.

There is no supported release yet, so no versions are covered by this policy.
