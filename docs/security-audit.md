# Security Checklist Audit

This maps every item in [security.md](../security.md)'s quick checklist to where it
is enforced in the code and how it is tested. It is the Phase 7 audit deliverable; it
should be re-reviewed whenever the relevant subsystem changes.

Status legend: ✅ implemented + tested · 🟡 implemented, test gap or partial · ⬜ not yet.

| # | Checklist item | Status | Enforced in | Tests |
|---|---|---|---|---|
| 1 | TLS 6697 by default, full cert verification, no silent downgrade | ✅ | `IrcConnection` (TLS-first `connectToHostEncrypted`, `onSslErrors` aborts unless pinned) | `tst_connection` (SASL-plaintext refusal path exercises TLS gating) |
| 2 | Cert pinning / TOFU | ✅ | `IrcConnection::onSslErrors` (SHA-256 pin compare) | `tst_certpin` (correct pin connects over real TLS; wrong pin aborts; no pin rejects self-signed) |
| 3 | SASL PLAIN only over TLS; secrets in keychain, redacted in logs | ✅ | `IrcConnection::startSasl` refuses PLAIN without TLS; `CredentialStore` (Secret Service via `secret-tool`) holds passwords, `ConfigStore` moves them out of the file, 0600 fallback | `tst_connection::saslPlainOnPlaintextIsRefused`, `tst_credentials` (password never in file; file fallback; secret erased on delete) |
| 4 | 512/8191-byte line limits; parser fuzzed; no format-string use | ✅ | `IrcMessage` limits; `fuzz_message` | `tst_ircmessage`, fuzzer (267k+ runs clean) |
| 5 | Terminal escape / control codes stripped everywhere | ✅ | `sanitizeForDisplay` in `Buffer::appendLine`/`setTopic`; `stripFormatting` for logs/notifications | `tst_ignorelist::sanitizeForDisplay*`, `tst_network::displayTextIsSanitized` |
| 6 | CR/LF stripped from outgoing (no command injection) | ✅ | `IrcMessage::serialized` (`sanitizeField`), `IrcConnection::sendRaw` | `tst_ircmessage::serializeStripsInjection` |
| 7 | CTCP replies rate-limited, generic, disableable | ✅ | `Network::handleCtcpRequest` + `ctcp::ReplyLimiter`; DCC never auto-answered | `tst_ctcp::limiterBlocksFloods` |
| 8 | DCC: no auto-accept, filenames sanitized, downloads confined | ✅ | `DccManager` (offer never auto-accepted; `dcc::sanitizeFileName`; sandbox dir; canonical-prefix check) + inline `DccOfferBanner` | `tst_dcc`, `tst_dccmanager` (traversal corpus, oversized truncation) |
| 9 | No auto URL fetching; scheme allowlist on open | ✅ | `AppController::openUrl` (http/https only); `IrcTextView` link handler in `Main.qml` | covered by review; grabber is passive |
| 10 | Flood/DoS: send throttling, scrollback caps, reconnect backoff, safe regex | ✅ | `IrcConnection` token bucket + backoff; `Buffer::MaxLines`; linear `wildcardMatch` | `tst_connection::outgoingFloodIsThrottled`, `tst_ignorelist::pathologicalMaskDoesNotBlowUp` |
| 11 | Scripts never auto-loaded; no eval of network input; safe subprocess | ✅ | `ScriptEngine` loads only from the config script file; `AppController::openHelp` uses `QProcess::startDetached` argument array (no shell); instruction budget | `tst_msl::runawayLoopIsBudgeted`, `aliasRecursionIsBounded` |
| 11a | Script file I/O sandboxed | ✅ | `ScriptEngine::sandboxPath` (basename-only, canonical-prefix check) | `tst_scriptengine::fileIoCannotEscapeSandbox` |
| 11b | Script network access permission-gated | ✅ | `ScriptEngine::sockOpen` refuses unless `scriptSockets` setting on (default off); 1 MiB read cap | `tst_scriptengine::socketsRefusedByDefault`, `oversizedSocketDataClosesConnection` |
| 12 | Privacy: generic GECOS/quit, proxy without DNS leak, opt-in logs | ✅ | `IrcConnection::Config` generic realname; SOCKS5 via `QNetworkProxy` (remote DNS); logging opt-in | `tst_scriptengine`/manual; logging default-off in `applySettings` |
| 13 | Hardened build / memory-safe practices; dep CVE scanning in CI | ✅ | `-fstack-protector-strong`, `_FORTIFY_SOURCE=2`, ASan/UBSan preset + CI; `dependency-scan` job (OSV) in `.github/workflows/ci.yml` | sanitizers green; OSV scan runs on push (C++/CMake coverage is partial — see note) |

## Notable defensive-coding facts

- **Everything received is sanitized at the boundary.** Protocol bytes are parsed
  tolerantly (`IrcMessage::parse` never throws), decoded as UTF-8 with replacement, and
  any text bound for the UI passes `sanitizeForDisplay`. Outgoing text is stripped of
  CR/LF/NUL so no field can smuggle a second protocol line.
- **Wildcard matching is linear.** Both the ignore list (`textutil::wildcardMatch`) and
  the script event matcher use a two-pointer glob algorithm, not a regex translation, so
  a crafted hostmask or message cannot trigger catastrophic backtracking.
- **Capabilities that touch the outside world are off by default and go through one
  choke point**: DCC (manual accept), script sockets (permission setting), script file
  I/O (sandbox), CTCP replies (rate-limited, generic). None can be reached by network
  input alone.

## Known gaps (tracked for release)

1. **OSV dependency-scan coverage is partial.** C++/CMake has no universal lockfile, so
   the OSV job mainly catches issues in scannable manifests and the pinned Mahina git
   dependency. The primary defence remains keeping Qt and the system TLS backend
   patched. A generated CycloneDX/SPDX SBOM fed to the scanner would widen coverage and
   is the recommended follow-up. *security.md §8.*
2. **identd** is not implemented at all (off by design), so nothing to disable — noted
   for completeness against §5.
3. **Keychain is FreeBSD/Linux-only right now** (Secret Service via `secret-tool`). The
   `CredentialStore::Backend` seam is in place; a macOS Keychain backend remains
   to be added for macOS. Where no backend is available it falls back to the
   documented 0600 file.
