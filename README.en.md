# StillTray

[中文](README.md) · [Download x64 Preview 2](https://github.com/Ggx21/StillTray/releases/tag/v0.1.0-preview.2) · [MIT license](LICENSE)

Switch from landscapes to portraits in the Windows notification area. Each display gets a different picture from the same group when there are enough files. StillTray runs locally and uses Windows to set static wallpapers.

![The StillTray library with a landscape group playing and twelve original sample illustrations](assets/library-en.png)

The [illustrations](tools/art.py) are examples. The app starts with an empty library on a new PC.

## Import existing groups

[Download the Windows x64 ZIP](https://github.com/Ggx21/StillTray/releases/download/v0.1.0-preview.2/StillTray-v0.1.0-preview.2-win-x64.zip), extract it and run `StillTray.exe`. Playback starts paused.

**Upgrading from Preview 1** requires exiting the old app first. Preview 2 reads your existing settings. The first confirmed import upgrades the file to a format Preview 1 cannot read. Back up `%LOCALAPPDATA%\StillTray\state.txt` before importing if you want to keep the option to downgrade.

- **Group by subfolder** takes a parent folder. `01 Mountains/Lake/sunrise.jpg` joins Mountains. Refresh picks up new pictures and categories while preserving group renames and manual exclusions. An explicit folder import can bring back deleted folder groups.
- **Import a CSV list** takes a UTF-8 CSV file, then a picture root. The two can live in separate places. Include `group,path` columns, with rows such as `Mountains,01 Mountains/Lake/sunrise.jpg`. Chinese headers `分类` and `相对路径` or `NAS 相对路径` also work. Only matched pictures enter a new CSV library. Reimport to append entries. Matching group names merge and existing memberships are retained.

Review the matches and skipped rows before confirming. Importing pauses playback. Use **Change folder** to return to a previous library. A Windows-readable share or mapped drive works for imports. The app reads images in place, so keep the share connected. Reading from it uses network bandwidth.

## Manual groups and playback

1. On Windows 10 or 11 x64, extract the ZIP and open `StillTray.exe`. Playback starts paused.
2. Choose a local folder. A wallpaper downloader such as Wallhaven can keep saving pictures there. Each folder has its own groups, initially Landscapes and People.
3. Click pictures to select them, then choose **Add to group**. One picture can belong to several groups. Use **+** to create a group from your selection.
4. Turn off any other wallpaper rotation timer. Select a group, click **Play group** and confirm. Browsing the sidebar alone leaves the desktop unchanged.
5. Close the window to keep StillTray running in the notification area. Right-click its icon to switch groups, pause, or quit. Each group remembers its position.

## Controls

- The settings menu offers a rotation interval, shuffle and optional `Ctrl+Alt+1` through `Ctrl+Alt+9` shortcuts for the first nine custom groups. Group numbers follow the order in the sidebar.
- Click multiple thumbnails, Shift-click a range, or use Ctrl+A. Enter adds the selection to a group. Delete removes the selection from the current custom group. Original files stay on disk.
- New files in a manual library appear in **Ungrouped**. Press F5 to rescan. Right-click a group to rename or remove it.
- **Restore previous pictures** tries to restore the static images from before this session. Use it before quitting, with the original files and displays still available. Quitting keeps the current wallpaper.
- `StillTray.exe --resume` starts in the tray and schedules the next change in the last group after one interval. An unavailable group stays paused. To enable this at login, register the command with Windows. `StillTray.exe --tray` starts paused in the tray. `StillTray.exe --quit` closes a running instance.

## Local data and limits

StillTray reads JPG, JPEG, PNG and BMP. A manual library scans the top level locally. Imports support up to 32 directory levels, 64 custom groups and lists up to 32 MiB. Reparse points, hidden files and offline placeholders are skipped. Manual memberships use relative paths.

Local folders work offline. The app contains no updater, telemetry, classification model or automatic startup registration. Thumbnail buffers are released on close to tray. `%LOCALAPPDATA%\StillTray\state.txt` holds folder paths, file names, group membership, playback positions and preferences. Exit before backing it up or deleting it. Keep that file out of public reports.

This preview is unsigned. The release includes SHA-256 checksums. To build from source, use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake 3.21 or later.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The application is `build\Release\StillTray.exe`. The [tests](CONTRIBUTING.md) use simulated displays and an off-screen renderer.
