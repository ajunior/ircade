# Changelog

All notable changes to IRCade are documented here.

## Unreleased

- **UI:** Modern flat desktop interface built on Mahina with a 54px activity rail, collapsible network/buffer treebar with live TLS/SASL status and self-identity footer, channel mode/TLS header pills, grouped filterable member list, flat composer with mIRC format toggles and UTF-8 byte counter, enriched `Ctrl+T` quick switcher, inline DCC offer security banner, and configurable date/time timestamp formats.
- **Icons & packaging:** Cross-platform flat IRCade icons (SVG, symbolic, macOS PNG), FreeBSD/Linux `ircade.desktop` and `cmake --install` rules, macOS `.app` bundle and DMG packaging scripts, optional `Qt6::DBus` for macOS builds, and flexible Mahina discovery (`find_package`, local sibling, or `FetchContent`).
- **i18n & help:** Complete `qsTr` internationalization with Brazilian Portuguese (`pt_BR`) translation catalog and offline bilingual help pages (`en`, `pt_BR`) opened via `F1` (`freesbee-help`).
- **Fixes:** Exposed `Network::requestChannelList()` to QML with live progress, caching, and rate-limit (`263`) handling.
