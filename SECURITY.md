# Security Policy

## Scope

NovOS is an **educational operating system** intended to run inside QEMU or VirtualBox. It is **not** intended for production use, deployment on real hardware handling sensitive data, or network-facing environments.

## Reporting Vulnerabilities

If you discover a security issue in NovOS:

1. **Do not** open a public GitHub issue (it would be immediately visible).
2. Email `security@novos.dev` with:
   - Description of the vulnerability
   - Steps to reproduce
   - Potential impact
3. You'll receive a response within 48 hours.
4. Once fixed, you'll be credited in the changelog (unless you prefer anonymity).

## Security in Educational Context

NovOS intentionally simplifies or omits some security features to keep the code understandable:
- No KASLR until Phase 15
- No stack canaries until Phase 15
- No SMEP/SMAP enforcement until Phase 15
- Simplified syscall validation

These are teaching choices, not oversights. Phase 15 adds real security hardening and explains each mechanism in depth.

## Kernel Exploit Research

If you find an interesting attack vector in NovOS that makes a good teaching example, consider:
1. Opening a `feature/security-example` PR to add it as a **debugging exercise** in the relevant Phase docs
2. Documenting the exploit class, the vulnerable code, and the fix

Kernel security vulnerabilities are excellent learning material when properly explained.
