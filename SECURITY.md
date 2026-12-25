# Security Policy

## Supported Versions

Only the latest release on the `master` branch receives security fixes.

| Version | Supported |
|---|---|
| `2.2.x` | Yes |
| `< 2.2.0` | No |

## Reporting a Vulnerability

Because Dax is a Unix shell with Landlock/seccomp sandboxing and an embedded Janet scripting runtime, please **do not** disclose security vulnerabilities in public GitHub issues.

Instead, report vulnerabilities privately using **GitHub Private Vulnerability Reporting**:

1. Go to the [Security tab](https://github.com/sameepkat/Dax/security).
2. Click **Report a vulnerability**.
3. Include as much detail as possible: affected version, OS/kernel, reproduction steps, and potential impact.

You can expect an initial acknowledgement within a few days, and we will coordinate a fix and disclosure timeline with you once confirmed.
