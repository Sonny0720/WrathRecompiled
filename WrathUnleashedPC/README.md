# Wrath Unleashed PC — 1.0.2

The playable sharing copy is in the sibling `Wrath Unleashed` folder. The Desktop copy is independent. Keep each game's GameData, MoviesPC, assets, SaveData and settings.ini together. Saves and settings are never part of routine source cleanup.

## Build

Requires the installed Visual Studio C++ toolchain, Windows SDK, CMake, and the sibling xboxrecomp sources. Existing generated game sources are in src/recomp/gen.

```powershell
cmake -S . -B build
cmake --build build --config RelWithDebInfo --target WrathUnleashedPC --parallel 4
```

The executable and debugging symbols are generated in build/RelWithDebInfo. Build outputs can be removed after publishing; run both commands above to rebuild them. The project launchers use the playable sharing copy, so they do not depend on the build folder. Packaging instructions are in tools/package_portable.py; packaging creates a new destination rather than updating an existing player's saves.

## Icons

assets/wrath-artwork.png is the supplied full artwork. assets/wrath-emblem.png is the generated transparent W/U companion. assets/wrath.ico embeds the emblem at small Windows sizes and the full artwork at large sizes. Both the executable and running window use this resource. tools/build_icons.py rebuilds it with Python and Pillow; assets/icon-prompt.txt records the generation prompt.

## Maintenance

Diagnostics are temporary and go in diagnostics/. Reusable launch fixtures are in tests/fixtures. Old verification records, update notes, replaced artwork, and backup sources were consolidated into the sibling Project Archives/maintenance-history-2026-10-20.zip; the cleanup manifest and icon release hashes are beside it. The game recreates its normal logs when run.

See PC_CONTROLS.md, DISCORD_SETUP.md and ONLINE_TESTING.md for current usage and testing.
