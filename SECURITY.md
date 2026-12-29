# Security Policy

## Supported versions

Only the latest release and the `main` branch receive security fixes.

## Reporting a vulnerability

Please do not report security problems in public issues. Report them privately
through GitHub instead: open the repository's **Security** tab and click
**Report a vulnerability**
(<https://github.com/ajunior/ircade/security/advisories/new>). Only the
maintainer sees the report.

Include what you can of:

- the IRCade version and operating system;
- the raw IRC line, DCC offer, or mSL script that reproduces the issue;
- what happened, and what you expected.

You will receive a response within 14 days. Once a fix is released, the
advisory is published with credit to you unless you prefer otherwise.

## What IRCade protects against

IRC is a hostile, untrusted text protocol. IRCade enforces defense in depth by
default (see [security.md](security.md) for the full design requirements and
[docs/security-audit.md](docs/security-audit.md) for the implementation audit):

- **Transport & auth:** TLS (`6697`) with full certificate verification is on
  by default, with optional SHA-256 certificate pinning (TOFU). Plaintext
  connections require explicit opt-in and never send SASL PLAIN credentials.
  Passwords are stored in the system keyring (`secret-tool`) when available,
  falling back to an owner-only (`0600`) config file.
- **Protocol hardening:** Incoming lines are strictly length-capped (512 /
  8191 bytes), parsed defensively without throwing, continuously fuzzed with
  libFuzzer (`fuzz/fuzz_message.cpp`), and sanitized of terminal escape
  sequences before reaching the UI. Outgoing lines strip CR/LF/NUL to prevent
  command smuggling.
- **DCC & links:** Incoming DCC file transfers and direct chats are never
  auto-accepted — they require explicit user confirmation with an IP exposure
  warning, sanitized filenames, and download-directory confinement. Links are
  never auto-fetched in the background and only `http://` / `https://` URLs
  are opened on click.
- **mSL scripting:** Scripts are never auto-loaded from network input, file
  I/O is confined to a sandbox directory, runaway loops and deep recursion are
  stopped by an instruction/depth budget, and script sockets (`/sockopen`) are
  disabled by default in Settings.
- **Privacy:** Generic GECOS/quit defaults, no identd, opt-in disk logging
  (`0600`), and SOCKS5 proxy support with remote DNS resolution.
