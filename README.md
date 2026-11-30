# KDE Control Center

A native Qt Widgets control center for KDE Plasma 6, inspired by Linux Mint MATE's classic Control Center.

## Architecture

- Discover installed KCMs and category metadata through KDE Frameworks, following the discovery implementation in plasma-gnome2-menubar.
- Preserve KDE authorization, platform and form-factor filters.
- Show dynamically discovered top-level categories, with their descendant modules flattened into alphabetical icon groups.
- Filter by module names, descriptions, available metadata keywords and group names.
- Right-click a module to add or remove it from Common Tasks. Shortcuts are stored in per-user settings; unavailable modules are not displayed.
- Launch the selected module independently using `kcmshell6` and its discovered plugin ID.
- Use the current Qt Widgets style, palette, fonts and icon theme. No MATE runtime dependencies or module-specific mappings.

This is an alternative frontend, not a replacement for KDE's configuration backend. KDE System Settings remains installed and unchanged.

## Build and test

Requires a C++20 compiler, CMake, Ninja, ECM, Qt 6 Widgets, KF6 Config and KF6 CoreAddons development packages. KDE's `kcmshell6` and installed KCMs are required at runtime.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
./build/bin/kde-control-center
```

After testing, install the executable and desktop launcher:

```sh
sudo cmake --install build
```

## Status

Initial implementation, awaiting build and visual validation on Plasma. GNOME 2 menubar integration is not yet implemented.

License: GPL-2.0-or-later.
