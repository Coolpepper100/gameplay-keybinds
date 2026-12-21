# Gameplay Keybinds (Geode v6.1.0 / GD 2.2091)

A standalone Geode mod for **Geometry Dash 2.2091 (Windows)** built with **Geode SDK v6.1.0**'s native keybind settings system.

## Features

- **Player 1 Controls:** Jump, Move Left, Move Right
- **Player 2 Controls:** Jump, Move Left, Move Right (with optional 1-player fallback so P2 keys can also control P1 in 1-player levels)
- **Practice & Level Controls:** Place Checkpoint, Remove Checkpoint, Toggle Practice Mode, Restart, Full Restart, Pause / Resume
- **Multi-Key Binding Support:** Assign multiple keys per action with safe hold tracking (releasing one key won't drop a hold if another key for the same action is still held, and held inputs are cleanly cleared on pause/reset/exit)
- **Vanilla Keybind Suppression:** Toggleable option to suppress built-in Geometry Dash gameplay keyboard controls while keeping Escape fallback safety if you ever unbind Pause
- **Safe Overlay Detection:** Ignores gameplay/pause hotkeys when Geode menus or modal popups are open

## Building the `.geode` File with GitHub Actions (No Local Toolchain Needed)

1. Create a new repository on GitHub (public or private).
2. Push this project folder to the repository:
   ```powershell
   git init
   git add .
   git commit -m "Initial commit"
   git branch -M main
   git remote add origin https://github.com/<your-username>/<your-repo>.git
   git push -u origin main
   ```
3. Open the **Actions** tab on GitHub and click the **Build Geode Mod** workflow run.
4. Once it finishes, download the **`gameplay-keybinds-win64`** artifact and extract `custom.gameplay-keybinds.geode`.

## Installing the Mod in Geometry Dash

1. Copy `custom.gameplay-keybinds.geode` into your Geometry Dash Geode mods folder (typically `<Geometry Dash folder>/geode/mods/`).
2. Launch Geometry Dash.
3. Open **Geode -> Installed -> Gameplay Keybinds -> Settings** (or Geode's built-in **Keybinds** menu) to customize any keybind.

## Building Locally (Optional)

If you prefer compiling on your PC instead of GitHub Actions, install:
- [Visual Studio 2022](https://visualstudio.microsoft.com/) with **Desktop development with C++**
- [CMake](https://cmake.org/) 3.21+
- [Geode CLI & SDK](https://docs.geode-sdk.org/getting-started/installation) (`geode sdk install`)

Then run:
```powershell
geode build
```
