# Changelog

## Unreleased

### Changed
- Account passwords are stored with a slow hash (PBKDF2-HMAC-SHA256, 128-bit salt) instead of one SHA-256. Existing passwords keep working and are converted at their next sign-in. Firmware up to 0.3.3 cannot read converted ones: after going back, the BOOT button resets the owner password.
- The web API no longer lets other websites read its answers (`Access-Control-Allow-Origin: *` is gone).
- `autoop`, `autohop`, `autovoice` and `exempt` `add` still save the entry for a channel the bot has not joined, but now say so: "I am not in #chan, so nothing happens until I join."
- `config.json` is stored without indentation, so every save writes less to flash.
- Changing accounts in the panel no longer makes the IRC connections wait for the flash.
- Wrong current passwords in the panel's password change count towards the sign-in pause.

### Fixed
- Saving a channel's settings could undo an auto-kick, access list or other channel change made at the same moment.
- A ban or mute lifted by somebody else stayed in `bans`, kept its person from automatic op and voice, and was lifted again when its time was up.
- Colour and style codes inside a forbidden word hid it, and the caps filter counted the hidden word `ACTION` of a `/me`.
- After a send that failed halfway, the connection stayed in use and the next line could be glued to the broken one. It now reconnects.
- A rehash that failed was reported as done; a restart from the panel ended without an answer.
- Signing out of the panel could leave the session open on the device, because the page reloaded before the request was sent.
- Rehash, reconnect and reboot buttons said they had worked even when the device refused.
- An empty nickname or ident in a network's settings falls back to the default, and the floating limit's numbers are kept between 0 and 1000.

## 0.3.3 - 2026-12-09

### Added
- Power saving: the CPU slows down while idle (40 MHz, 80 MHz while Wi-Fi works, full speed when a driver asks for it), about half the power and a cooler board. On by default; **Bot Behaviour > Power Saving** switches it off. After a crash or hang restart the device runs at full speed until the next restart.
- A leaf beside the LED on the home page and in the panel: green while power saving is on, an outline while it is off, explained on hover. While saving, the CPU speed reads as a range (40–240 MHz) there and in `sysinfo`.
- The sign-in form opens with the cursor in the username field: type it, Tab, the password, Enter.
- Firmware updates (file upload and online) run at full speed whatever the power saving setting.

## 0.3.2 - 2026-11-29

### Added
- A filter exemption list for each channel: a hostmask or services account there that the filters leave alone, without any rights (`exempt`, or **Members & Access > Access Lists**).
- Filter settings of a channel's own, over the general ones (**Members & Access > Filters**).
- A forgotten owner password: holding the BOOT button for 10 seconds gives the owner accounts the default password, which then has to be replaced (**Bot Behaviour > Password Recovery**).
- Auto-kick entries by services account (`account:name`) and by real name (`realname:*pattern*`).
- The channel's whole ban and mute list as the server has it, with who set each entry, and a button to lift it (**Members & Access > Bans & Mutes**).
- A moderation history that can be searched, kept across restarts (**History** tab).
- Custom replies such as `!rules`, and announcements said every so often (**Replies & Announcements** tab).

## 0.3.1 - 2026-11-29

### Changed
- Built with ESP-IDF 6.1.1 instead of 5.2.2, which no longer receives fixes. An update over the web keeps the board's bootloader and settings.
- About 18 KB more free internal RAM: the Wi-Fi code runs from flash.
- The web server task uses 2 KB less stack (it needed at most about 5.3 KB of its 10 KB).
- The LED on the home page and in the panel is redrawn only when its colour changes, and not at all in a hidden tab.
- The TCP/IP task has 1 KB more stack.
- Building needs the cJSON component, which the first build downloads.

### Fixed
- A request whose body arrived only in part was handled with the missing part as zero bytes; it is now refused, and a slow sender is waited for.

## 0.2.2 - 2026-11-29

### Added
- **Members & Access** on each channel card (it was **Members & Bans**): a menu for each member with half-op, mute, kick, ban and auto-kick, and adding to or removing from the channel's lists; bans, mutes and auto-kicks of a typed nickname or mask; and the lists themselves, with who present each entry means. Somebody signed in to services is listed by account, anybody else by hostmask.
- The server capabilities `multi-prefix`, `chghost` and changes announced through `cap-notify`.
- `MONITOR`: the bot takes its nickname back also when whoever holds it shares no channel with it.

### Changed
- The auto-op, half-op and voice lists moved from the channel card into **Members & Access**.
- Adding somebody to a list gives the mode at once, even if it was taken from them earlier in the same visit.

### Fixed
- Somebody holding several ranks was taken to hold only the highest, so that voice or half-op went unnoticed after a deop.
- A changed host could pass for a quit and rejoin, or stay unnoticed.
- `akick` did not accept `&` channels.

## 0.2.1 - 2026-11-27

### Added
- A successful sign-in to the web panel is reported on the report channel as a security report, with the account, its role and the address.
- Commands `kickban` (`kb`), `invite`, `bans`, `passwd` (change your own password in private), `topiclock` and `modelock`.
- Filters, all off to begin with, for web addresses and channel adverts, mass highlighting, nickname change floods, and join and part floods (**Guardian Rules**).
- Topic and mode locks per channel: what is changed is put back.
- **Members & Bans** on each channel card: who is there, with op, voice, kick and ban buttons, and the bot's bans and mutes with the time left and a button to lift them.
- **Signed In Now** in **Manage Users**: panel and IRC sessions, with sign-out.
- A device whose IRC connection, main loop or web panel stops responding restarts by itself.
- The newest log lines survive a restart or a crash.
- Alerts to a webhook or an ntfy topic when a network stays away, after a restart caused by a fault, and when memory runs low, with a test button.
- The panel also opens as `http://polibot.local/` (the name can be changed or switched off).
- **Trusted Proxy Addresses** for a panel behind a reverse proxy: sign-in reports, the session list and the lockout then use each visitor's address. A notice offers to trust a proxy that is not listed yet.
- **Manage Users** under **Admin & Users** opens a table of the accounts, with a colour for each role, how the bot recognises each one without a password, search, a role filter and sorting.

### Changed
- Channel roles are entered one row each, instead of as one line of text.
- The firmware is built for speed instead of for debugging.
- Pages and scripts are sent compressed (about a third of the size), and only again after an update.
- The panel stops asking for news while it is not on screen, and asks only for new log lines.
- The foot of the home page shows the author, where to ask and the source code in three labelled columns.

### Fixed
- Saving a new account under an existing username replaced that account; it is refused now.
- The role of the account edited last stayed selected for the next new one.
- A channel role typed without a colon was dropped, which could remove the roles the account already had.

## 0.2.0 - 2026-11-27

### Added
- **Online Updates** under Firmware & Backup: looks for newer releases at `gcanosa/esp32-polibot` on **Check Now**, or by itself every so many hours (off by default), shows a notice in the panel and installs on request.
- Releases are signed. One is offered only with the project's signature, and installed only if the download is the very image that was signed.
- The home page links to the source code and downloads.

## 0.1.5 - 2026-11-26

First public release, on GitHub as `gcanosa/esp32-polibot` under the MIT license.

### Added
- `hop` and `dehop` as short forms of `half` and `dehalf`.
- Auto-op, auto half-op and auto-voice lists for each channel of each network: hostmasks, services accounts and the bot's own accounts, from the channel cards or with `autoop`, `autohop` and `autovoice`.
- Timed voice per channel (`timevoice`): voice after a set time there, paused while the channel is moderated or locked down, remembered across rejoins and restarts, and lost on a devoice, kick, ban or mute.
- Automatic operator for admins can be switched per channel.
- **Commands After Connecting** per network, such as `/mode -x`.
- The home page says who wrote the software and where to ask: irc.SekurNet.org, #SekurNet.

### Changed
- A new device starts with the network SekurNet (irc.SekurNet.org) over TLS on port 6697 with certificate verification, and the examples use it. Saved settings are not touched.
- Operator status for admins and list entries is also given after joining: on `login`, when services report an account, and when the bot is opped.
- A mute or a ban removes voice first.
- The unused `web.auth_token` is gone from the default settings.

### Fixed
- **Security:** an account hostmask naming only a nickname or ident, such as `*!alice@*`, was trusted without a password. Only a mask that names a host is now; others need `login`.
- Removing all of a user's channel roles in the panel reported success and kept them.
- The bot stood still while a command on IRC, or an automatic lockdown, wrote the settings to flash. Such changes now apply at once and are written in the background.

## 0.1.4 - 2026-11-26

### Added
- A new look for both pages in white, grey, black and bordeaux, light and dark, with a switch.
- The home page says the whole application runs on the microcontroller, with a picture of the board.
- **Scan Now** in **WiFi Setup** lists the networks in range, to pick one; the name can still be typed.
- Icons and one style for every button on both pages.
- The status LED can be switched off, and its blink interval set (**Status LED** tab).
- Quick violet flashes while somebody has the status page on screen.
- `half` / `dehalf` and `owner` / `deowner`, on servers that offer those ranks.

### Changed
- Both pages fit phone screens better: equal buttons in the navigation and device rows, tabs in an even grid, status cards two to a row.
- The status LED blinks slowly in the colour of the connection state instead of staying lit; quick white flashes in between show a signed-in web panel.
- The event log shows time, source and kind in colour, newest first, with a filter, and no longer jumps while older lines are being read.
- `op`, `voice` and their relatives take several nicknames at once, and apply to whoever asks when none is named.
- `help` asked in a channel now answers in the channel, listing the general commands; **Bot Behaviour > Help** restores the answer by notice.

### Fixed
- **Clear / Refresh** did not clear the event log. **Clear** now empties it (admin).
- The panel showed an enabled entry message with a sample text for channels that had none saved, although nothing was sent.

## 0.1.3 - 2026-11-25

### Added
- The on-board RGB LED shows the connection status, and blinks white while someone uses the web panel.
- `help <command>` explains a command with an example.
- `sysinfo`: processor, load, memory, storage, temperature, Wi-Fi signal and uptime in one line.
- Alternative nickname per network, then numbered ones, when the nickname is taken; the bot takes its own back when it is freed.
- SASL sign-in to services, falling back to NickServ; optional account name per network.
- A home page with the board's specifications and live load. The control panel moved to `/panel`.
- **Status LED** tab: a colour for each state and a brightness slider.
- An on-screen copy of the status LED next to the title on both pages.
- PoliBOT logo on both pages and as the browser icon.
- A navigation bar, a separate row for device actions, and the tabs on one line.
- Operator status is tracked. The bot asks the services for it, spares channel operators from the filters, and says so when it cannot act.
- Joining again after a kick, a ban, an invite-only or full channel, with growing delays; invitations are accepted.
- Outgoing messages are paced, commands from people without a role are limited, and failed sign-ins are paused (IRC and web).
- Raid protection: join floods and the same text from several users, reported or answered with an automatic lockdown. Netsplits are not counted.
- Bans by host, timed bans and mutes (`ban nick 2h`), a saved auto-kick list (`akick`), and escalation from warning to mute to ban.
- A password protected report channel per network.
- `seen` and `tell`.
- Bot mode (user mode `+B`) per network, where the server offers it.
- Every behaviour setting in the web panel (**Guardian Rules**, **Bot Behaviour**, **IRC Settings**).
- Settings backup and restore for owners.
- Staff can be recognised by their services account (per user, `network/account`), as well as by hostmask or password.
- Passwords for guarded `+k` channels, in the panel or with `join #channel password` in private.
- The restart reason and low internal memory are reported to the report channel.

### Changed
- The floating channel limit (`+l`) is adjusted every 30 seconds instead of on every join and part, comes down gradually, is removed and held back for three minutes after the bot joins a channel, and keeps room for users lost in a netsplit. The timings are under **Bot Behaviour**.
- The default password must be changed at the first sign-in, and no longer works over IRC.
- `/api/status` needs a sign-in (the home page uses `/api/system`).
- Idle web sessions expire (30 minutes by default, adjustable); at most eight are kept.
- Wi-Fi and TCP/IP buffers use external RAM first.
- The bot asks every server for its capabilities.
- Raid protection only reports until it is told to lock channels down (**Guardian Rules > Raid Protection**).
- The source is split into modules (`logic`, `memory`, `irc`, `web_api`), and the panel into a stylesheet and scripts.
- The bot's lists and the configuration live in external RAM; rate limit tables have a fixed size.
- `help` lists your commands with the configured prefix. Asked in a channel, it answers you privately by notice.
- Changing the nickname no longer reconnects the network.

### Fixed
- Channel messages starting with the command prefix skipped the flood, word and capitals filters.
- Commands claimed success when the bot was not an operator.
- Filters could kick channel operators who had no bot account.
- The reason was not reported when joining again after a kick was refused.
- Switching the floating limit off in the panel left the last `+l` on the channel.
- Changing nickname restarted the flood count.
- The NickServ password was sent before registration, where servers reject it.
- Pressing Enter in the sign-in dialog now signs in.
- The bot lost track of itself when the server gave it a different nickname.

## 0.1.2 - 2026-11-25

### Added
- IRC commands `ban`, `unban`, `quiet`, `unquiet`, `entrymsg`, `badwords`, `join`, `part`, `say`, `masskick` and `admin`.
- **Change My Password** in the web panel, for every signed-in account.
- WiFi reconnects by itself, opens the setup access point after 30 seconds offline, and applies saved WiFi settings without a reboot.
- WiFi status and address in the web panel.

### Changed
- Shorter CTCP VERSION and `!version` reply.
- Passwords are no longer sent to the browser: they show as `********`.
- Reading the configuration and the logs requires a login.
- A new password signs that account out everywhere else.
- Network changes apply at once, also while a connection attempt is still in progress.

### Fixed
- `/api/config` showed the WiFi and NickServ passwords to anyone.
- `!dynlimit` with something other than a number crashed the device.
- A short or invalid access point password caused a boot loop.
- The only owner account could be demoted, locking everyone out.
- User names and roles were not validated, and could inject code into the web panel.
- Saving a network in the web panel could undo channels changed from IRC.

## 0.1.1 - 2026-11-25

First numbered release of the native ESP32-S3 port.

### Added
- Firmware updates (OTA) by web upload, URL or the IRC `ota` command, with automatic rollback.
- Up to 4 IRC networks at once, managed from the web panel; each with its own channels, logins and channel rules.
- Add and remove channels from the web panel.
- NTP & Timezone and Firmware Update tabs.
- Option to accept self-signed certificates for IRC over TLS.
- Version number in the web panel, `!status`, `!version` and the CTCP VERSION reply.

### Changed
- Saving server settings reconnects the affected network automatically.
- A catch-all hostmask (`*!*@*`) or a nick-only mask no longer identifies a user: a login is required.
- Configuration partition reduced to 512 KB, which makes saving much faster (applies on a USB flash).

### Fixed
- The project did not compile, and crashed at boot.
- Saved IRC settings were ignored at boot.
- Settings could not be saved from the web panel.
- Saving channel settings erased all guardian rules and crashed the device.
- Every user was treated as owner: all joiners were opped and nobody was moderated.
- IRC over TLS could not connect.
- The web panel could freeze when settings were re-applied.
- Anonymous web visitors could run owner commands; administrators could take over owner accounts.
- A power cut during a save could lose the configuration.
