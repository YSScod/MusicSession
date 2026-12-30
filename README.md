# Music Session

A rhythm action game inspired by *Guitar Hero* and the Nokia N-Gage era, built natively in Symbian C++ for classic Series 60 smartphones.

🌐 **[Official Promo Page & Web Portal](https://musicsession.sergeyyablochko.workers.dev/)**  
📥 **[Download Latest Release (`MusicSession.sis`)](https://musicsession.sergeyyablochko.workers.dev/#download)**

---

## Screenshots

| Gameplay | Track Selection |
| ![Gameplay Screenshot](docs/assets/gameplay_screen.png) | ![Menu Screenshot](docs/assets/main_menu_screen.png) |

---

## System Requirements

* **Operating System:** Symbian OS 6.1, 7.0s, or 8.x (Series 60 1st & 2nd Edition)
* **Tested Devices & Compatibility:** Nokia 7650, N-Gage, N-Gage QD, 3650, 6600, 6630, and compatible S60 devices / emulators (EKA1)
* **Audio:** Hardware MIDI & WAV playback support
* **Storage:** ~100 KB of free internal or memory card space

---

## Controls

| Key | Action |
| :--- | :--- |
| **`1` / `4` / `7`** | Hit Left Lane Notes |
| **`2` / `5` / `8`** | Hit Center Lane Notes |
| **`3` / `6` / `9`** | Hit Right Lane Notes |
| **D-Pad / Joystick** | Menu Navigation & Selection |
| **Left / Right Softkey** | Confirm / Pause / Back |

---

## Installation

1. Download `MusicSession.sis` from the **[Releases](https://github.com)** page.
2. Transfer the `.sis` file to your Symbian smartphone via Bluetooth, IR, USB, or memory card reader.
3. Open the file on your device using the built-in File Manager (or FExplorer / X-plore) and follow the on-screen installation prompts.
4. Launch **MusicSession** from your application menu.

---

## Building from Source

This project is written in C++98 using native Symbian idioms (`CleanupStack`, descriptors, two-phase construction) without STL dependencies.

* **SDK:** Series 60 1st Edition SDK v1.2 (Symbian OS 6.1)
* **Toolchain:** GCC (`ARMI` release target), Perl 5.6.1, `bldmake`, `abld`, `makesis`
* Run `build.bat` in the root directory with `EPOCROOT` properly configured to compile the `.app` binary and package the `.sis` installer.

---

## License & Copyright

### Source Code
The source code in this repository is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see the [LICENSE](LICENSE) file for details. You are free to study, modify, and distribute forks of the code, provided any derivative works remain open-source under the same GPL-3.0 license and retain original attribution.

### Trademarks, Artwork & Assets
The game title **Music Session**, custom logos, promotional artwork, and original visual/audio assets are **© 2026 YSScod**. While the source code is open under GPL-3.0, unofficial forks or modified builds may not use the **Music Session** name or official branding to represent themselves as an official release without prior permission.
