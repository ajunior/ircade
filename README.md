# IRCade

[![CI](https://github.com/ajunior/ircade/actions/workflows/ci.yml/badge.svg)](https://github.com/ajunior/ircade/actions/workflows/ci.yml)

> A fast, secure desktop IRC client with mSL scripting — built in C++20 / Qt 6 / QML on [Mahina](https://github.com/ajunior/mahina).

IRCade is designed as a first-class IRC client for
[Freesbee](https://github.com/freesbee-desktop/freesbee) on FreeBSD, and also
targets Linux and macOS. It combines classic IRC clarity with a modern flat
interface, strong security defaults, and an mIRC-compatible scripting engine
(`mSL`).

## Highlights

- **Secure by default:** TLS on port `6697` with full certificate verification,
  optional SHA-256 certificate pinning, SASL authentication (never over
  plaintext), system keyring integration (`secret-tool`, `0600` fallback), and
  SOCKS5 proxy support with remote DNS.
- **Clean flat UI:** Dark and Light themes, 54px tool rail, collapsible network
  and channel treebar with live `TLS` / `PLAIN` badges, grouped filterable
  member list, configurable date/time timestamps, `Ctrl+T` quick switcher, and
  inline DCC offer confirmation banner.
- **mIRC power features:** mSL-compatible aliases, `on <EVENT>` handlers, and
  nicklist popups (with loop/recursion budgets and opt-in sockets), `/list`
  channel directory, passive URL grabber, DCC SEND/CHAT, mIRC color/formatting
  codes, ignore & `MONITOR` notify lists, and opt-in local logging.
- **Localized & documented:** Follows the system language (`pt_BR` included)
  and ships offline bilingual help (`F1` in Freesbee Help).

## Layout

```
ircade/
├── CMakeLists.txt          # C++20, Qt 6, Mahina (system / sibling / FetchContent)
├── ircade.desktop          # FreeBSD / Linux desktop entry
├── assets/icons/           # app icon (SVG, symbolic, macOS 1024px PNG)
├── core/                   # ircade-core: protocol engine, TLS, CAP/SASL, DCC, models
├── script/                 # ircade-script: mSL parser and sandboxed runtime
├── app/                    # QML desktop application and AppController
├── translations/           # Qt Linguist catalogs (pt_BR)
├── packaging/macos/        # macOS .app plist, entitlements, icns & DMG scripts
├── docs/help/              # offline help pages (en, pt_BR) for F1 on Freesbee
├── tools/probe/            # ircade-probe headless CLI
├── tests/                  # Qt Test unit & integration suite (17 suites)
└── fuzz/                   # libFuzzer harness for the protocol parser
```

## Dependencies

Qt 6.5+, CMake 3.21+, Ninja, and a C++20 compiler. `Qt6::DBus` is optional and
used on FreeBSD/Linux for desktop notifications; `Qt6::LinguistTools` is
optional and compiles `.qm` translations (without it, IRCade builds in English
only).

On FreeBSD:

```sh
pkg install cmake ninja git qt6-base qt6-declarative qt6-tools
```

CMake resolves Mahina automatically in this order:
1. `-DIRCADE_USE_SYSTEM_MAHINA=ON` (`find_package(Mahina)`),
2. a sibling checkout at `../mahina` (override with `-DMAHINA_DIR=...`), or
3. `FetchContent` from `https://github.com/ajunior/mahina.git`.

## Building & Testing

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Presets in [CMakePresets.json](CMakePresets.json) also support `asan`
(Clang + ASan/UBSan) and `fuzz` (libFuzzer):

```sh
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
cmake --preset fuzz && cmake --build build-fuzz --target fuzz_message
./build-fuzz/fuzz/fuzz_message -max_len=9000 build-fuzz/corpus
```

### Installing (FreeBSD / Linux)

```sh
cmake --install build --prefix /usr/local
```

### Packaging (macOS)

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./packaging/macos/package.sh
```

## Keyboard Shortcuts

- `Ctrl+T` — Quick switcher (channels, DMs, and actions)
- `Ctrl+E` — Networks
- `Ctrl+L` — Channel list (`/list`)
- `Ctrl+U` — URL grabber
- `Ctrl+D` — File transfers (DCC)
- `Ctrl+R` — mSL Script manager
- `Ctrl+,` — Settings
- `Alt+Up` / `Alt+Down` — Previous / next buffer
- `Ctrl+W` — Close current channel or DM
- `F1` — Open offline Help

## Security

> [!IMPORTANT]
> Please do not report security problems in public issues: use GitHub's private
> reporting ([Report a vulnerability](https://github.com/ajunior/ircade/security/advisories/new))
> instead. See [SECURITY.md](SECURITY.md), [security.md](security.md), and
> [docs/security-audit.md](docs/security-audit.md).

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## License

BSD-2-Clause. See [LICENSE](LICENSE).
