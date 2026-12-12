# Guitar Speech app icon

Chosen 2026-12-10: **H1 Big Talker**. The Talking Pick (teal pick, cartoon eyes, open smile, orange tongue)
tilted −8° and filling 100% of the icon's height on the Mac (95% on iPhone, 2026-12-11), with two voice arcs (blue inner, orange outer) on the Stage
Black gradient. Both arcs are parts of circles centred on the middle of the mouth (pick-local point 60, 74;
radii 28.75 and 37.75 in the pick's 120-unit box), so the sound reads as coming out of the mouth. The mark is
nudged 3.5% left so the arcs clear the right edge.

Before it (2026-12-06): **T01 Refined Classic**, the same pick upright at about 60% of the icon's height, from the
brand book's "Talking Pick icon candidates": https://claude.ai/artifact/TfmRPKamVxcoHCXxkmuBDT
Its sources and renders are kept in `t01-refined-classic/`.

Before that (2026-12-05): **01 Speech Pick** (blue pick, three dots) and its runner-up **P01 Tri-dot**, kept in
`speech-pick/` for reference.

| File | Used for |
|---|---|
| `ios-light.svg` → `app-icon-ios.png` | iPhone/iPad default icon. Full-bleed 1024 square, opaque (the system rounds the corners). Also the App Store icon. |
| `ios-dark.svg` → `app-icon-ios-dark.png` | Dark home screen. Transparent background; the system draws the dark backdrop. |
| `ios-tinted.svg` → `app-icon-ios-tinted.png` | Tinted home screen. Light grey pick, darker grey face and arcs; the system tints it. |
| `macos.svg` → `app-icon-macos.png` | Mac Standalone app (Dock, Finder, Launchpad). macOS shape baked in: 824 px rounded square, 100 px margin, soft shadow, faint edge so it reads in a dark Dock. The artwork is clipped to the rounded square. |
| `layer-pick.svg`, `layer-face.svg` | Layers for Icon Composer (background fill `#0E0F12`). The face layer includes the voice arcs. |
| `pick-mark.svg` → `pick-mark.png` | T01's pick alone, cropped tight (docs, small marks). |
| `header-tilted-talker.svg` | **T07 Tilted Talker** (the pick tilted −12° with two voice arcs): the logo beside the current "Guitar Speech" name in the app's header, chosen 2026-12-06. Drawn from the same shapes in `SimpleView.cpp` (`drawTiltedTalker`). Its arcs are the older placement; the app icon is H1. The runtime title is still text-drawn; B03 owns that code rename. |

The product name is now **Guitar Speech**. The Talking Pick artwork is unchanged; this directory contains icon
artwork, not the wordmark. See [`../README.md`](../README.md) and [`../../../docs/brand-name.md`](../../../docs/brand-name.md)
for current brand guidance.

Where it's wired:
- **iOS app** (`apps/ios/GuitarSpeak`): `GuitarSpeak/Assets.xcassets/AppIcon.appiconset` (default, dark, tinted) + `ASSETCATALOG_COMPILER_APPICON_NAME = AppIcon`.
- **JUCE Standalone / AU / AUv3** (`src/app/CMakeLists.txt`): `ICON_BIG` = `app-icon-macos.png` on Mac, `app-icon-ios.png` for the iOS build. Re-run CMake configure after changing it.

Regenerate PNGs (headless Chrome renders the SVGs exactly, shadow included):
```
C="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
"$C" --headless=new --hide-scrollbars --force-device-scale-factor=1 --default-background-color=00000000 \
     --window-size=1024,1024 --screenshot="$PWD/app-icon-ios.png" "file://$PWD/ios-light.svg"
magick app-icon-ios.png -alpha off app-icon-ios.png   # the default iOS icon must be opaque
```
(`rsvg-convert -w 1024 -h 1024 in.svg -o out.png` works too, if librsvg is installed.) Then copy the three
iOS PNGs into the asset catalog as `AppIcon.png`, `AppIcon-Dark.png`, `AppIcon-Tinted.png`.

## Optional: Liquid Glass with Icon Composer
iOS/macOS 26+ render asset-catalog icons fine, but a layered `.icon` gets the full glass, clear and tinted treatment.
1. Open Icon Composer, set the background fill to `#0E0F12`.
2. Drag in `layer-pick.svg`, then `layer-face.svg` above it (glass on for the pick, off for the face).
3. Save as `AppIcon.icon` next to `Assets.xcassets` in `apps/ios/GuitarSpeak/GuitarSpeak/`. Keep the same name, `AppIcon`; it replaces the asset-catalog icon on 26+.
