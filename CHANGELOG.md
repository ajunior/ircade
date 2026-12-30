# Changelog

All notable changes to IRCade are documented here.

## 0.45.0

Initial public release of **IRCade** for FreeBSD (Freesbee), Linux, and macOS.

### Highlights
- **Protocol & security engine (`ircade-core`):** TLS on port `6697` by default with full certificate verification and optional SHA-256 certificate pinning (TOFU), IRCv3 capability negotiation, SASL authentication (refused on plaintext), SOCKS5 proxy support with remote DNS, ISUPPORT/casemapping, CTCP rate limiting, DCC SEND/CHAT with filename sanitization and download-directory confinement, ignore & `MONITOR` notify lists, and continuous libFuzzer parser coverage.
- **mSL scripting (`ircade-script`):** mIRC-compatible `alias` commands, `on <EVENT>` handlers, nicklist popup menus, sandboxed file I/O, instruction/recursion budgets, and opt-in script sockets (`/sockopen`).
- **Modern flat desktop UI (`Mahina`):** Dark and Light themes, 54px activity rail, collapsible network/buffer treebar with live `TLS`/`PLAIN` badges and identity footer, channel mode/TLS header pills, grouped filterable member list, flat composer with mIRC format toggles and UTF-8 byte counter, enriched `Ctrl+T` quick switcher, inline DCC offer security banner, `/list` channel directory with live progress, passive URL grabber, and configurable date/time timestamp formats.
- **Cross-platform, i18n & help:** FreeBSD/Linux `.desktop` + `cmake --install` rules, Linux AppImage, universal macOS DMG, Brazilian Portuguese (`pt_BR`) translation, and offline bilingual help (`F1` in Freesbee Help).
