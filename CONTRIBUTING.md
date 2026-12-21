# Working on StillTray

Build from the [English guide](README.en.md) or [中文说明](README.md). Windows builds use the static MSVC runtime. The app does not require Python or any downloaded library.

## Source map

| Path | What to change |
| --- | --- |
| `src/library.cpp` | Groups, per-folder settings, rotation order, rollback and restore |
| `src/platform.cpp` | Windows Imaging Component decoding, directory scanning and the desktop wallpaper interface |
| `src/import.cpp` | CSV validation, folder grouping, matching and previews |
| `tests/imports.hpp` | Group import, nested paths, exclusions and state compatibility |
| `src/main.cpp` | Event loop, tray menu, folder notifications, keyboard shortcuts and thumbnail worker |
| `src/ui.cpp` | Drawing and click targets in logical pixels |
| `tests/tests.cpp` | File handling, the rotation planner, simulated displays and optional read-only diagnostics |
| `tests/view.hpp` | Isolated session and rendering checks, compiled only into StillTrayReview |

## Checks

Run `ctest --test-dir build -C Release --output-on-failure`. The tests use temporary pictures, simulate a failure on the second display and verify the first display rolls back. The review executable never applies wallpaper to a real monitor.

Optional checks for a local Windows session:

```powershell
.\build\Release\StillTrayTests.exe "C:\Pictures"
```

This diagnostic enumerates connected displays and decodes pictures, reporting only counts. Pass a state file as the second argument to verify the group sizes for that exact folder.

For a gallery whose folder names correspond to its CSV categories, run `StillTrayTests.exe --compare-imports <root> <list.csv>`. It compares the two sets of group memberships and checks repeat imports. The comparison uses directory entries, so empty test files work. The CSV and gallery contents stay private.

To recreate the sample library and previews, run these commands from the repository root. Python with Pillow is only needed to draw the sample scenes and icon.

```powershell
python tools/art.py
.\build\Release\StillTrayReview.exe build\scenes build\preview zh
.\build\Release\StillTrayReview.exe build\scenes build\preview-en en
```

## Manual release checks

Use a desktop where changing the wallpaper is acceptable. Disable other wallpaper timers. Start with two known static pictures and two groups with at least four pictures each.

- Check that opening the app and selecting a group leave the desktop untouched.
- Press Play and confirm. Both monitors should change to different pictures in the selected group.
- Switch groups from the tray, then switch back. Verify playback resumes at the next pair.
- Pause, let one interval elapse and check that both pictures stay put.
- Add a picture to the watched folder and verify it appears under Ungrouped. Remove a group and confirm the files stay on disk.
- Restore the original pair before exiting. Check hotkey conflicts, display changes and mixed display scaling separately.

Please include Windows version, display count, scaling and reproduction steps in issue reports. Use the sample images for screenshots. Avoid posting personal paths, wallpaper collections or state files.
