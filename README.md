# OuchGUI

A lightweight, native GTK4 graphical interface written in C for the [`ouch`](https://github.com/ouch-org/ouch) archive utility on Arch Linux.

## Features
* **Decompress** archives (`.zip`, `.tar.gz`, `.tar.zst`, `.7z`, `.tar.xz`, `.rar`, etc.) into any folder.
* **Compress** individual files or entire folders into your chosen format.
* **Live terminal output** streamed asynchronously without freezing the window.
* **Native GTK4 UI** that automatically matches your desktop theme.

---

## Installation (Arch Linux)

### Option 1: Download Prebuilt Package (Recommended)
1. Go to the **[Releases](https://github.com/dev-saifan/OuchGUI/releases/)** page on GitHub.
2. Download the latest `ouchgui-*.pkg.tar.zst` file.
3. Install it using `pacman` (this automatically installs `gtk4` and `ouch` if needed):
   ```bash
   sudo pacman -U ~/Downloads/ouchgui-*.pkg.tar.zst
   ```

### Option 2: Build from Source
Clone the repository and build/install the package locally with `makepkg`:
```bash
git clone https://github.com/dev-saifan/OuchGUI.git
cd OuchGUI
makepkg -sic
```

---

## Usage
Launch **OuchGUI** from your desktop application menu or run it directly from the terminal:
```bash
ouchgui
```

## License
GPL-3.0-or-later
