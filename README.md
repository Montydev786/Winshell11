# Win11 Shell for Winlator (Wine 10.10 custom)

Source: `brunodev85/wine-10.10-custom`. This repo holds the **modified sources**, a setup app and the GitHub Actions build.

## Layout
| Path | What it is |
|---|---|
| `wine-overlay/programs/explorer/` | Full `programs/explorer` source from your zip. **`systray.c` is modified** (centered Win11 taskbar, Win10 taskbar, classic mode, dark/light, accent, running indicators, clock, reserved work area, live reload). The workflow copies this over the Wine checkout. |
| `docs/explorer-systray-changes.diff` | Exactly what changed in `systray.c`. |
| `installer/Win11ShellInstaller.c` | Setup window: scans `Z:\opt\wine\lib\wine\{i386,x86_64}-windows` and every `Z:\home\*\.wine\drive_c\windows\{system32,syswow64}`. Tick/untick each folder and file; "Do NOT replace" mode; verified backups; architecture check; rollback; restore. |
| `settings/Win11Settings.c` | Taskbar style (Win11 / Win10 / Classic), taskbar dark/light, height, window colours light/dark and modern metrics. |
| `.github/workflows/build.yml` | Builds `explorer.exe` (i386 + x86_64), the installer and the settings app; packages `Win11Shell-Winlator.zip`. |

## DLLs
No DLL is modified. Window title bars, borders and menus are drawn by `win32u`, which is a Unix library (`win32u.so`) and cannot be rebuilt reliably on a GitHub runner for Winlator. The settings app changes window colours and metrics through the normal system colour / non-client metrics registry values instead, so stock Wine draws them. The `payload/` folder format still accepts any DLL, so the installer can replace one later.

## Status
Nothing here has been compiled or run yet (the authoring environment had no mingw and no network). Expect the first Actions run to need fixes. Not implemented: Start menu replacement, context-menu engine, File Explorer replacement, icon/theme packs, profiles, diagnostics.

## Build
1. Push this repo to GitHub.
2. Actions -> *build-win11-shell* -> Run workflow (set `wine_ref` if the branch is not `main`).
3. Download `Win11Shell-Winlator`. If a job fails, send me the log.

## Install in Winlator
1. Unzip; keep `payload` next to `Win11ShellInstaller.exe`.
2. Run the installer in a container (Z: must show the imagefs).
3. Tick folders/files, then **Install**, or choose **Do NOT replace anything** to only check and install `Win11Settings.exe`.
4. Restart the container, run `Win11Settings.exe` and pick Windows 11 or Windows 10 mode.

Files are replaced only if they already exist in the target and the architecture matches. Backups: `<target>\Win11Backup\<timestamp>`. Settings are per container. Copy your containers before the first run.
