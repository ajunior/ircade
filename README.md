# ircade

A desktop IRC client in C++20 / Qt 6 / QML built on the
[Mahina](https://github.com/adjamilton-junior/mahina) component library, aiming for
mIRC feature parity — including an mSL-compatible scripting language.

See [PLAN.md](PLAN.md) for the roadmap and [security.md](security.md) for the security
requirements every feature must satisfy.

## Layout

| Directory | Contents |
|---|---|
| `core/` | `ircade-core` — protocol engine: parser, TLS connection, CAP/SASL, ISUPPORT, state models. No UI dependencies. |
| `app/` | The QML application (Mahina UI). |
| `tools/probe/` | `ircade-probe` — headless CLI that exercises the full engine against a real server. |
| `tests/` | Qt Test unit + integration suites (includes an in-process mock IRC server). |
| `fuzz/` | libFuzzer harness for the protocol parser. |

## Building

Requires Qt ≥ 6.5 and the Mahina source tree as a sibling directory
(`../mahina`, override with `-DMAHINA_DIR=...`).

```sh
cmake --preset default     # uses ~/Qt/6.11.1/gcc_64; adjust CMAKE_PREFIX_PATH as needed
cmake --build --preset default
ctest --preset default
```

Other presets: `asan` (clang + ASan/UBSan, engine + tests only), `fuzz` (libFuzzer),
`release`.

## Trying it

```sh
# Headless engine probe
./build/tools/probe/ircade-probe irc.libera.chat --nick mynick --join '#test' -v

# UI shell (phase 0 placeholder)
./build/app/ircade

# Fuzz the parser
cmake --preset fuzz && cmake --build build-fuzz
./build-fuzz/fuzz/fuzz_message -max_len=9000 build-fuzz/corpus
```
