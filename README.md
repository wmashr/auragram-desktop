<div align="center">

# AuraGram Desktop

**The privacy-first, family-safe, zero-clutter Telegram client for Windows & Desktop.**

[![License: GPL v2+](https://img.shields.io/badge/License-GPLv2+-10E88A.svg?style=flat-square)](LICENSE)
[![Upstream](https://img.shields.io/badge/Based%20on-tdesktop%207.5.4-0EA5E9.svg?style=flat-square)](https://github.com/telegramdesktop/tdesktop)
[![Website](https://img.shields.io/badge/Website-wmashr.github.io%2Fauragram-10E88A.svg?style=flat-square)](https://wmashr.github.io/auragram/)
[![Android](https://img.shields.io/badge/Android-wmashr%2Fauragram-FF5500.svg?style=flat-square)](https://github.com/wmashr/auragram)

Maintained by **[@wmashr](https://github.com/wmashr)** • Built for calm, distraction-free messaging on Desktop.

</div>

---

## Why AuraGram Desktop?

AuraGram Desktop brings the same **Brave-like privacy & family-safe focus** of [AuraGram for Android](https://github.com/wmashr/auragram) to desktop, compiled cleanly from the official open-source [`telegramdesktop/tdesktop`](https://github.com/telegramdesktop/tdesktop) core:

| Pillar | What AuraGram Desktop Does |
| :--- | :--- |
| **Family-Safe Media Shield** | 1-on-1 DMs and group/channel avatars always stay 100% normal. Unverified public group/channel media stays blurred until you click **Trust Group (24h)** — triggering **1 single Gemini AI audit** of the latest 10 messages (0 API calls while scrolling), followed by a 24-hour trust cooldown. |
| **35,234-Keyword Offline STEM Fallback** | If Gemini AI is offline or no key is configured, verified study communities (Combined Maths, Physics, ICT, Revision 2024–2030) auto-approve immediately, while other clean groups unlock after a 48-hour safety cooldown. |
| **Zero Ads & Zero Clutter** | Blocks global public search, Public Posts, Stories, Similar Channels, Proxy Sponsors, Sponsored Channel Ads, and Premium/Stars/Gift upsells. Locks Sensitive Content filtering ON. |
| **WhatsApp-Style Secret Code Vault** | Move any chat into the Hidden Chat Vault. Once a SHA-256 **Secret Code** is set in **Settings → AuraGram Shield**, vaulted chats vanish completely from Settings and unlock exclusively when you type your Secret Code into the main Search Bar. |
| **Extended Tabs & Comfort** | Hide the `"All Chats"` folder tab, compact icon-only folder sidebar, Unlimited Local Pins, Hide Phone Number in Settings, Hide Typing/Recording status, and right-click **AI Translate (Gemini)** using your own free Gemini key. |
| **Zero Telemetry** | Built with `DESKTOP_APP_DISABLE_CRASH_REPORTS=ON` and `DESKTOP_APP_DISABLE_AUTOUPDATE=ON`. Zero personal API keys are ever committed or bundled in public releases. |

---

## Downloads

- **Windows x64 Portable Release:** [GitHub Releases →](https://github.com/wmashr/auragram-desktop/releases)
- **Android APK Release:** [wmashr/auragram Releases →](https://github.com/wmashr/auragram/releases)
- **Official Website:** [https://wmashr.github.io/auragram/](https://wmashr.github.io/auragram/)

---

## Building from Source (Windows x64)

Follow upstream [`docs/building-win.md`](docs/building-win.md) with your own Telegram `API_ID` and `API_HASH` from [my.telegram.org](https://my.telegram.org):

```bat
cd Telegram
configure.bat x64 -D TDESKTOP_API_ID=YOUR_ID -D TDESKTOP_API_HASH=YOUR_HASH -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON -D DESKTOP_APP_DISABLE_CRASH_REPORTS=ON
cmake --build ..\out --config Release --parallel
```

Or run the included GitHub Actions workflow [`.github/workflows/release-windows.yml`](.github/workflows/release-windows.yml) with `TELEGRAM_API_ID` and `TELEGRAM_API_HASH` set in your repository's **Actions Secrets**.

---

## License

AuraGram Desktop is free and open-source software licensed under the **GNU General Public License v2 or later (GPLv2+)**, in full compliance with upstream Telegram Desktop.
