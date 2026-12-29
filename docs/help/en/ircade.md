# IRCade

IRCade is a fast, secure desktop IRC client with mIRC-compatible scripting
(mSL), TLS by default, SASL authentication, and a clean flat interface.

## Connecting to a network

Open **Networks** (**Ctrl+E**) or click the server icon in the left rail to
connect to a saved network or add a new one:

- **TLS is enabled by default** on port `6697` with full certificate
  verification. Plaintext connections (`6667`) require explicit opt-in and
  never send SASL passwords.
- **SASL** authenticates before you join channels so your credentials are
  never sent as plain `NickServ` messages. When a system keyring
  (`secret-tool`) is available, passwords are stored there instead of on disk.
- **SOCKS5 proxy** routes both the connection and DNS lookups through the
  proxy (for example Tor on `127.0.0.1:9050`).

## Channels and conversations

- Use **Channel list** (**Ctrl+L**) or `/list` to browse and filter channels
  on the active network, then click **Join**.
- Press **Ctrl+T** (or click **Jump to…**) to switch channels, open private
  messages, or trigger any action from the keyboard.
- Double-click a channel's topic in the header to edit it.
- Click a nick in chat or in the member list to insert it into the composer;
  right-click a nick in the member list for Query, Whois, Op/Voice, Kick,
  Ignore, and any script-defined menu items.
- Press **Tab** / **Shift+Tab** in the composer to complete nicks, channels,
  and `/commands`, and **Up** / **Down** to walk input history.

## Common commands

| Command | Action |
|---|---|
| `/join #channel [key]` | Join a channel |
| `/part [reason]` | Leave the current channel |
| `/query nick [message]` | Open a private conversation |
| `/msg target text` | Send a message without switching windows |
| `/me action` | Send an action line |
| `/nick newnick` | Change your nickname |
| `/topic [text]` | View or set the channel topic |
| `/whois nick` | Look up user information |
| `/list` | Request the server's channel directory |
| `/ignore mask` / `/unignore mask` | Mute or unmute a hostmask |
| `/notify nick` / `/unnotify nick` | Watch online status via `MONITOR` |
| `/away [reason]` / `/back` | Mark yourself away or back |
| `/dcc send nick /path/file` | Offer a direct file transfer |
| `/dcc chat nick` | Start a direct peer-to-peer chat |

## Formatting and timestamps

- Use **Ctrl+B** (bold), **Ctrl+I** (italic), **Ctrl+U** (underline),
  **Ctrl+K** (color), and **Ctrl+O** (reset) — or click **B / I / U / K** in
  the composer — to insert classic mIRC formatting codes.
- Open **Settings** (**Ctrl+,**) to choose your preferred timestamp format
  (`2026-12-29 00:34`, `29/12 00:34`, time with day dividers, time only, or
  hidden) and optionally enable the aligned nick column in channels.

## Links, DCC, and scripts

- **URL Grabber** (**Ctrl+U**) lists links seen in chat locally. IRCade never
  fetches link previews in the background; only `http://` and `https://` URLs
  open when you click them.
- **DCC** (**Ctrl+D**) is never auto-accepted. Incoming file transfers and
  direct chats appear in a warning banner at the top of the conversation
  reminding you that peer-to-peer connections expose your IP address.
  Filenames are sanitized and confined to your download directory.
- **mSL Scripts** (**Ctrl+R**) let you define custom `alias` commands,
  `on <EVENT>` handlers, and nicklist popup menus. Only load scripts you
  trust; runaway loops and deep recursion are stopped automatically, and
  script sockets (`/sockopen`) are disabled by default in **Settings**.

## Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+T | Quick switcher (buffers and actions) |
| Ctrl+E | Networks |
| Ctrl+L | Channel list |
| Ctrl+U | URL grabber |
| Ctrl+D | File transfers (DCC) |
| Ctrl+R | mSL Script manager |
| Ctrl+, | Settings |
| Alt+Up / Alt+Down | Previous / next buffer |
| Ctrl+W | Close current channel or DM |
| F1 | Open this help page |
