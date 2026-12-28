# Security Considerations for Building an IRC Client

This document lists the security requirements and considerations that must be followed
when designing and implementing this IRC client. IRC is an old, text-based protocol with
many historical client vulnerabilities (CTCP abuse, format-string bugs, DCC exploits,
control-code injection). Treat **everything received from the network as hostile input**.

---

## 1. Transport Security

- **Use TLS by default.** Connect on port 6697 (IRCS) unless the user explicitly opts out.
  Plaintext port 6667 should require an explicit `--insecure`-style choice.
- **Verify server certificates properly**: hostname verification against the SNI/hostname,
  full chain validation against the system trust store. Never ship with verification
  disabled, and never silently fall back to "accept any cert."
- Support **certificate/key pinning** (e.g. pinning a server's SPKI fingerprint) as an
  opt-in for networks with self-signed certs, with a trust-on-first-use (TOFU) warning UI
  rather than blind acceptance.
- Require **modern TLS versions** (TLS 1.2 minimum, prefer 1.3) and sane cipher suites;
  rely on the platform TLS library defaults rather than hand-picking ciphers.
- Send **SNI** and use the TLS library's session APIs correctly (no renegotiation hacks).
- If supporting **STARTTLS** (deprecated in IRC), be aware of stripping attacks: never
  downgrade to plaintext if STARTTLS fails; abort the connection instead.

## 2. Protocol Parsing and Input Handling

- **Enforce message length limits.** Lines are max 512 bytes (or larger with the
  `message-tags` capability: 8191 bytes of tags + 512 of message). Reject or truncate
  oversized lines instead of buffering unboundedly — unbounded buffering is a memory-DoS
  vector.
- **Parse defensively.** Malformed prefixes, missing parameters, empty trailing params,
  invalid numerics, and garbage bytes must never crash the client. Fuzz the parser
  (e.g. with AFL/libFuzzer or property-based tests).
- **Never use received text in format strings.** Classic IRC client CVEs were
  `printf(msg)`-style format-string bugs. Always `printf("%s", msg)` or the language
  equivalent.
- **Validate UTF-8 / encodings.** Handle invalid byte sequences by replacement, not by
  crashing or by passing raw bytes to the UI layer. Beware of encoding-based spoofing
  (RTL overrides, homoglyphs in nicks).
- **Strip or safely render control codes.** mIRC color/formatting codes (0x02, 0x03,
  0x1D, 0x1F, etc.) and especially raw terminal escape sequences (ESC, 0x9B CSI) must
  never reach the terminal/UI unfiltered — terminal escape injection can rewrite the
  screen, change the window title, or in some terminals execute actions. Whitelist the
  formatting codes you support; strip everything else, including in nicks, channel
  names, topics, and CTCP payloads.
- **Sanitize outgoing messages too**: strip CR/LF (`\r`, `\n`) and NUL from anything the
  user or a script sends, otherwise an attacker who controls part of a message can
  inject arbitrary IRC commands (command injection / message smuggling).

## 3. CTCP, DCC, and Auto-Responses

- **Rate-limit and restrict CTCP replies.** VERSION, PING, TIME, CLIENTINFO responses
  can be used for fingerprinting and for flood amplification (one channel message
  triggering replies from every client). Rate-limit replies, respond only to directed
  queries, and let users disable CTCP replies entirely.
- **Minimize information disclosure**: CTCP VERSION/TIME leak OS, client version, and
  timezone. Make the reply generic or configurable; never include OS build details,
  usernames, or paths.
- **DCC is dangerous by design** (direct peer-to-peer connections):
  - Never auto-accept DCC SEND (file transfers) or DCC CHAT. Require explicit user
    confirmation showing the sender, filename, size, and the peer IP.
  - **Sanitize received filenames**: strip path separators (`/`, `\`), leading dots,
    NULs, and reserved names to prevent path traversal (`../../.bashrc`) and overwrite
    attacks. Save into a dedicated download directory only; never execute anything.
  - Validate DCC handshake fields (IP as integer, port ranges); reject ports < 1024 and
    the "0 port" reverse-DCC tricks unless explicitly supported and confirmed.
  - Remember DCC **exposes the user's IP address** to the peer — warn users.
- **No automatic code execution paths.** No auto-run of received scripts, no
  URL auto-fetching/auto-preview by default (it leaks the user's IP and User-Agent to
  arbitrary URLs pasted in channels and enables tracking/deanonymization).

## 4. Authentication and Credential Handling

- **Prefer SASL** (via IRCv3 capability negotiation) over NickServ `IDENTIFY` messages.
  Support at minimum SASL PLAIN (only ever over TLS) and preferably
  **SCRAM-SHA-256** and **EXTERNAL** (TLS client certificates / CertFP).
- **Never send credentials over plaintext connections.** If the connection is not TLS,
  refuse to perform SASL PLAIN or auto-identify, and warn the user.
- **Store secrets safely**: use the OS keychain/secret service where available
  (Keychain, libsecret, Windows Credential Manager). If storing in a config file,
  never log it, set file permissions to owner-only (0600), and document the risk.
  Never hardcode credentials or commit them to the repository.
- **Mask secrets in logs and UI**: server passwords, SASL payloads (`AUTHENTICATE`
  base64 blobs), and OPER passwords must be redacted from debug logs and raw-log views.
- Support **client TLS certificates (CertFP)** as a password-less option.

## 5. Privacy

- **IP address exposure**: the user's IP/hostname is visible to the server and (without
  a cloak) to other users via WHOIS. Document this; support connecting via
  SOCKS5/Tor proxy for users who need it, and make sure DNS resolution goes through the
  proxy too (no DNS leaks).
- **Ident daemon**: do not run or answer identd by default; it leaks local usernames.
- **Away/quit/part messages and realname (GECOS) fields** default to generic values,
  not the OS username or hostname.
- **Logging**: chat logs contain private conversations. Make logging opt-in or clearly
  visible, store logs with owner-only permissions, and provide an easy way to disable
  or purge them. Never transmit logs anywhere (no telemetry containing message content).
- Honor `STATUSMSG`/query privacy: don't leak read receipts or typing notifications
  (IRCv3 `+typing`) without user consent.

## 6. Flood, DoS, and Resource Limits

- **Outgoing throttling**: implement send-queue throttling so the user (or a script)
  can't trigger a server-side flood kill; respect server `RATELIMIT`-style hints.
- **Incoming limits**: cap scrollback memory, cap the number of channels/queries a
  server can force open (e.g. via forced JOIN), cap nick-list sizes, and cap per-line
  processing cost (regex on untrusted input must not be susceptible to catastrophic
  backtracking — use RE2-style engines or timeouts for user-defined highlight regexes).
- **Reconnect backoff**: exponential backoff with jitter on reconnect, so the client
  never hammers a server.
- Protect against **highlight/notification bombing** (mass mentions): rate-limit
  notifications, sounds, and any expensive per-message work.

## 7. Scripting, Plugins, and Extensibility

If the client supports scripts/plugins:

- **Treat scripts as untrusted by default**: no auto-loading scripts from downloads,
  chat, or DCC. Load only from an explicit user-configured directory.
- Document clearly that plugins run with full client privileges; if feasible, sandbox
  them (separate process, restricted API, WASM, or an embedded interpreter with no
  filesystem/network access unless granted).
- **Never eval network input.** No feature may pass received message content into an
  interpreter, shell, or template engine.
- Shell out safely: if any feature executes external commands (e.g. `/exec`, URL
  openers, notification hooks), pass arguments as arrays (no shell string
  interpolation) and sanitize anything derived from network data.
- **URL opening**: when the user clicks a URL, validate the scheme against an allowlist
  (`http`, `https`) before handing it to the OS opener — `file:`, `javascript:`, or
  custom schemes can be attack vectors.

## 8. Memory Safety and Secure Coding

- Prefer a memory-safe language; if using C/C++, ban unbounded string functions
  (`strcpy`, `sprintf`, `gets`), compile with hardening flags (`-fstack-protector-strong`,
  `-D_FORTIFY_SOURCE=2`, PIE, RELRO) and run the test suite under ASan/UBSan.
- **Fuzz the protocol parser and any binary handling (DCC) continuously.**
- Zero out credential buffers after use where the language allows.
- Keep dependencies (TLS library above all) minimal, pinned, and updated; watch for
  CVEs in them (enable Dependabot/OSV scanning in CI).

## 9. UI Spoofing and Social Engineering Surface

- Render nicks, channel names, and topics so they can't spoof client UI (e.g. a nick
  containing formatting that mimics a system message or a `--- Connected ---` divider).
  Visually distinguish server/system messages from user messages by more than text.
- Beware of **nick homoglyph impersonation**; consider highlighting first-time
  senders or offering nick comparison cues where practical.
- Never auto-execute "helpful" instructions from services or ops (e.g. a message saying
  "type /server evil.example.com" is a classic attack — commands must only run when the
  user types them; pasted multi-line text must not be sent as commands without
  confirmation, and a leading `/` in pasted text deserves a prompt).

## 10. Configuration and Update Security

- Ship **secure defaults**: TLS on, cert verification on, CTCP replies minimal, DCC
  auto-accept off, logging off (or clearly disclosed), identd off.
- Config files may contain secrets — create them with 0600 permissions.
- If the client self-updates or fetches script/plugin lists, do so only over HTTPS with
  signature verification of the payload.
- Provide a `SECURITY` contact / vulnerability disclosure policy for the project.

---

## Quick Checklist

- [ ] TLS 6697 by default, full certificate verification, no silent downgrade
- [ ] SASL (PLAIN-over-TLS / SCRAM / EXTERNAL); secrets in OS keychain, redacted in logs
- [ ] 512/8191-byte line limits enforced; parser fuzzed; no format-string use of input
- [ ] Terminal escape sequences and unknown control codes stripped everywhere
- [ ] CR/LF stripped from outgoing messages (no command injection)
- [ ] CTCP replies rate-limited, generic, and user-disableable
- [ ] DCC: no auto-accept, filenames sanitized, downloads confined to one directory
- [ ] No auto URL fetching; URL scheme allowlist on open
- [ ] Flood/DoS limits: send throttling, scrollback caps, reconnect backoff, safe regex
- [ ] Scripts/plugins never auto-loaded; no eval of network input; safe subprocess calls
- [ ] Privacy: generic GECOS/quit messages, proxy support without DNS leaks, opt-in logs
- [ ] Hardened build flags / memory-safe language; dependency CVE scanning in CI
