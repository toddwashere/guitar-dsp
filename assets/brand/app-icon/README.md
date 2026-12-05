# Guitar Speak app icon

Chosen 2026-12-05: **01 Speech Pick** (Talk-blue pick, three dots, tilted −12°) on Stage Black.
Runner-up: **P01 Tri-dot** (`alt-tridot-light.svg` / `app-icon-alt-tridot.png`), kept for a possible alternate icon.
Design canvas: https://claude.ai/artifact/TfmRPKamVxcoHCXxkmuBDT

| File | Used for |
|---|---|
| `ios-light.svg` → `app-icon-ios.png` | iPhone/iPad default icon. Full-bleed 1024 square, opaque (the system rounds the corners). Also the App Store icon. |
| `ios-dark.svg` → `app-icon-ios-dark.png` | Dark home screen. Transparent background; the system draws the dark backdrop. |
| `ios-tinted.svg` → `app-icon-ios-tinted.png` | Tinted home screen. Light grey pick with the dots cut out; the system tints it. |
| `macos.svg` → `app-icon-macos.png` | Mac Standalone app (Dock, Finder, Launchpad). macOS shape baked in: 824 px rounded square, 100 px margin, soft shadow, faint edge so it reads in a dark Dock. |
| `layer-pick.svg`, `layer-dots.svg` | Layers for Icon Composer (background fill `#0E0F12`). |

Where it's wired:
- **iOS app** (`apps/ios/GuitarSpeak`): `GuitarSpeak/Assets.xcassets/AppIcon.appiconset` (default, dark, tinted) + `ASSETCATALOG_COMPILER_APPICON_NAME = AppIcon`.
- **JUCE Standalone / AU / AUv3** (`src/app/CMakeLists.txt`): `ICON_BIG` = `app-icon-macos.png` on Mac, `app-icon-ios.png` for the iOS build. Re-run CMake configure after changing it.

Regenerate PNGs: `rsvg-convert -w 1024 -h 1024 ios-light.svg -o app-icon-ios.png` (strip alpha from the default iOS icon: App Store icons must be opaque).

## Optional: Liquid Glass with Icon Composer
iOS/macOS 26+ render asset-catalog icons fine, but a layered `.icon` gets the full glass, clear and tinted treatment.
1. Open Icon Composer, set the background fill to `#0E0F12`.
2. Drag in `layer-pick.svg`, then `layer-dots.svg` above it (glass on for the pick, off for the dots).
3. Save as `AppIcon.icon` next to `Assets.xcassets` in `apps/ios/GuitarSpeak/GuitarSpeak/`. Keep the same name, `AppIcon`; it replaces the asset-catalog icon on 26+.
