# gui-002 B03 rename inventory

## Question

What `Guitar Speak`, `GuitarSpeak`, and `guitarspeak` references exist on current local `main`, and which are user-facing names, persistence/install paths, or internal identifiers for the B03 implementation card?

## Summary

The inventory was taken from commit `c69107cff0c710394b733b92dbdefee92ebb6b0a` (`main`, 2026-12-07) with the exact command:

```sh
rg -n -I -H 'Guitar Speak|GuitarSpeak|guitarspeak' src apps tools scripts assets README.md --glob '*' --glob '!**/build/**' --glob '!**/DerivedData/**'
```

It returned 133 matching lines in 43 files. The references fall into four practical groups:

1. User-visible product copy: Mac/iPhone UI, Logic/product metadata, permission text, document display names, README instructions, and log text.
2. Persistence and install paths: Application Support, logs, caches, recordings, old component cleanup, and development launch/quit helpers.
3. Internal identifiers: CMake/Xcode target names, Swift types and source folders, UTI/schema names, AU codes, environment variables, and scheme metadata.
4. Bundled or historical content: kit credits, personas, brand guidance, and comments. These must be kept within the repository rule not to change bundled content unless the plan explicitly covers content.

The implementation card `gds-008` should change group 1 and the user-data/install portions of group 2, while preserving the explicit D40/D42/D44 exceptions below. It should make the product-name constant the source for every Mac user-data/log/cache path; the current code repeats the literal in `AppPreferences`, `PluginLogger`, `PrerenderCache`, `PackStore`, and `PluginProcessor`. D42 explicitly requires no migration code: Todd accepts a one-time folder move and loss of old data, documented below.

## Findings

### Approved exceptions and compatibility boundaries

| Decision | Inventory consequence |
|---|---|
| D40 | Keep `PLUGIN_MANUFACTURER_CODE TdBF` and `PLUGIN_CODE GtSp`; neither code appears in this grep because they are already unrelated to the old spelling. Do not rename them while changing display metadata. |
| D42 | Keep source directories, CMake targets, Swift types, Xcode targets, schemes, source file names, and class names such as `GuitarSpeakStandaloneApp` and `GuitarSpeakApp` until F06. `GuitarSpeak` path/target hits below are therefore internal unless they are display text. |
| D44/D66 | Replace shipped bundle IDs with the approved `guitarspeech` IDs in the B03 implementation. The old `guitarspeak` IDs are product configuration, not internal class names. The current inventory has three old IDs: CMake Mac, CMake iOS/AUv3, and the SwiftUI app. The JUCE iPhone app is `com.toddbfisher.guitarspeech`; the AUv3 extension is `com.toddbfisher.guitarspeech.auv3`; the Mac AUv2 component is `com.toddbfisher.guitarspeech.component`; the SwiftUI lab is `com.toddbfisher.guitarspeech.lab`. |
| D26 | Keep `.gspeak` and the product term “Speak Kit”. A display label that says “Guitar Speak Kit” is still product copy and should become “Guitar Speech Kit”; the format extension, UTI compatibility identifier, and “Speak Kit” term are not renamed. |

### Complete classification table

Each row covers every matching line in the command output. Line numbers are from current local `main`.

| File and lines | Classification | B03 treatment / reason |
|---|---|---|
| `README.md:48` | User-facing product copy | Change Logic listing to Guitar Speech. |
| `README.md:58` | Install/example path | Change example component filename to Guitar Speech; document the one-time manual folder move called for by B03. This is not migration code. |
| `src/ai/AppPreferences.cpp:122` | Persistence path | Change `Application Support/Todd B Fisher/Guitar Speak` to the shared product-name path constant. |
| `src/ai/AppPreferences.h:78` | Internal persistence schema | Keep XML root `GuitarSpeakPrefs`; it is an internal persisted schema name, not display text. |
| `src/util/PluginLogger.h:11` | Log path/documentation | Update the documented log path to Guitar Speech. |
| `src/util/PluginLogger.cpp:43-46` | Log path and user-visible log text | Source the subdirectory/name root from the product-name constant; update the welcome line. |
| `src/audio/PrerenderCache.cpp:88` | Cache path | Source the Application Support folder from the product-name constant. |
| `src/app/PackStore.cpp:373` | Kit persistence path | Source the Mac Application Support folder from the product-name constant. iOS remains its Documents/Sounds path. |
| `src/app/PackStore.h:116` | Persistence-path documentation | Update the documented Mac path. |
| `src/app/PluginProcessor.h:219` | Internal comment | Keep the historical/internal `Guitar Speak` song-store comment only if it is not user-visible; update it when changing the adjacent path for accuracy. |
| `src/app/PluginProcessor.h:830,833` | Persistence path and documentation | Source the song-store path from the product-name constant and update the comment. |
| `src/app/PluginProcessor.cpp:666` | Log-path documentation | Update the comment to Guitar Speech. |
| `src/app/CaptureBar.cpp:177` | Persistence-path documentation | Update the Mac recordings path comment. |
| `src/app/CaptureBar.cpp:180` | Persistence path | Source the Mac recordings folder from the product-name constant. |
| `src/app/CaptureBar.cpp:604` | User-facing error | Change the product name to Guitar Speech. |
| `src/app/SimpleView.cpp:618,1672,2661` | User-facing UI copy | Change About/title/error copy to Guitar Speech; preserve “Speak Kit” as the file-type term in the damaged-kit message. |
| `src/app/KitInbox.h:12` | User-facing file-import copy in comment | Update the documented “Open in …” action to Guitar Speech. |
| `src/app/KitDemo.h:11,41` | Internal development command/path | Keep `GUITAR_SPEAK_*` environment variables and executable/class path until the internal rename phase; update only if the helper is intended to exercise the new installed display path. |
| `src/app/TalkDemo.h:14` | Internal development command/path | Keep `GUITAR_SPEAK_TALK_DEMO` and source/target naming under D42; update an executable display path only if the helper needs to launch the renamed bundle. |
| `src/app/StandaloneApp.cpp:54,56,183` | Internal class/type names | Keep `GuitarSpeakStandaloneApp`; D42 explicitly defers class and target renames. |
| `src/app/CMakeLists.txt:3` | Product configuration | Change product name to Guitar Speech. This controls the standalone app, plugin display name, and the install component name. |
| `src/app/CMakeLists.txt:7` | Internal comment | Update descriptive text if needed; keep `GuitarSpeak` source-folder reference under D42. |
| `src/app/CMakeLists.txt:10` | Bundle ID | The current `GUITAR_DSP_BUNDLE_ID` is the JUCE standalone iPhone app identity and must become `com.toddbfisher.guitarspeech`; the AUv3 extension alone receives `com.toddbfisher.guitarspeech.auv3` through format-specific configuration. Do not assign `.auv3` to the standalone app. |
| `src/app/CMakeLists.txt:21` | Bundle ID | Change the Mac app identity to `com.toddbfisher.guitarspeech`; the direct-download/development Mac AUv2 component must use the separate approved `com.toddbfisher.guitarspeech.component` ID. |
| `src/app/CMakeLists.txt:27` | User-facing document association comment | Update product wording while preserving `.gspeak` and “Speak Kit”. |
| `src/app/CMakeLists.txt:64,66` | User-facing permission text | Change both permission strings to Guitar Speech. |
| `src/app/GSpeakDocumentType.plist:5` | User-facing/document-association comment | Update wording while retaining the `.gspeak`/Speak Kit exception. |
| `src/app/GSpeakDocumentType.plist:12,44` | Internal document UTI | Keep `com.toddbfisher.guitarspeak.kit` for file-association compatibility unless a later format decision explicitly changes it. |
| `src/app/GSpeakDocumentType.plist:14,37` | User-facing document display name | Change “Guitar Speak Kit” to “Guitar Speech Kit”; keep the “Speak Kit” term and `.gspeak` format. |
| `scripts/dev/build-agent.sh:20` | Internal build-agent bundle identifier | Update only if the helper is intended to target the new bundle ID; it is tooling, not shipped product metadata. |
| `scripts/dev/build-agent.sh:56,59-61,79` | Development process/install paths | Update quit and log lookup paths to the renamed app/log folder so local development does not target stale Guitar Speak paths. Preserve helper semantics and internal script names. |
| `apps/ios/GuitarSpeak/GuitarSpeak/ContentView.swift:87,146` | User-facing iPhone UI copy | Change navigation title and Files/recordings text to Guitar Speech, but keep the `GuitarSpeak` Documents folder if it is an internal app folder/path covered by D42; confirm against the B03 iPhone path decision. |
| `apps/ios/GuitarSpeak/GuitarSpeak/RootView.swift:4,36` | Internal comments | Keep source/type name `GuitarSpeak`; change prose only if it describes user-visible upcoming product copy. |
| `apps/ios/GuitarSpeak/GuitarSpeak/GuitarSpeakApp.swift:3,6` | Internal comments | Keep source/type references under D42; update prose only where it is intended to describe the user-visible product. |
| `apps/ios/GuitarSpeak/GuitarSpeak/GuitarSpeakApp.swift:8` | Internal Swift type | Keep `GuitarSpeakApp` under D42. |
| `apps/ios/GuitarSpeak/GuitarSpeak/Live/LiveListener.swift:157` | User-facing error | Change Settings path label from Guitar Speak to Guitar Speech. |
| `apps/ios/GuitarSpeak/GuitarSpeak/Audio/InputRecorder.swift:20` | User-facing error | Change Settings path label from Guitar Speak to Guitar Speech. |
| `apps/ios/GuitarSpeak/GuitarSpeak/ReportView.swift:178` | User-facing report text | Change report header to Guitar Speech. |
| `apps/ios/GuitarSpeak/GuitarSpeak/Speak/SpeakView.swift:6,12,177` | Internal comments/documentation | Keep source/plugin folder/type references under D42; update prose that describes the product where appropriate. |
| `apps/ios/GuitarSpeak/GuitarSpeak/Speak/SpeakView.swift:29,42,243,401` | User-facing iPhone UI/status copy | Change Start/status/navigation text to Guitar Speech; preserve “Speak” as the tab/feature term. |
| `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:10,14,16,35,43,51,53,64,66,69,70,88,102,248,257` | Internal Xcode project/target/product identifiers | Keep `GuitarSpeak` product, target, source-folder, and project names until F06. |
| `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:191,193,223,225` | User-facing display/permission text | Change display name to `GS Lab` per D44 and change microphone permission text to Guitar Speech only if this target is the JUCE app; verify target ownership before editing. |
| `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj:205,237` | Bundle ID | Set the SwiftUI lab to `com.toddbfisher.guitarspeech.lab` per D44/D66. |
| `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/xcshareddata/xcschemes/GuitarSpeak.xcscheme:3,25-27,53-55,70-72` | Internal Xcode scheme/build metadata | Keep scheme, blueprint, and app filename references under D42. |
| `apps/ios/README.md:1` | User-facing documentation title | Change to Guitar Speech; retain source-folder/project names where they are code paths. |
| `apps/ios/README.md:17-18,48-49,78,80` | Internal project/source paths and identifiers | Keep `GuitarSpeak` paths, target, and filenames under D42. |
| `apps/ios/README.md:21` | Bundle ID documentation | Change to the approved `guitarspeech` ID and document the lab ID separately. |
| `apps/ios/README.md:43,87` | User-visible iPhone storage path | Decide and document the B03 user-visible folder name consistently; do not rename source folders. |
| `apps/ios/README.md:88` | User-facing feature copy | Change product name to Guitar Speech; retain “Speak” as the feature/kit term. |
| `tools/kitbuilder/README.md:1` | Tool documentation | Product name in the kit-builder title; update if the tool is part of the shipped/user-facing workflow, otherwise leave as tooling documentation and note it. |
| `tools/kitbuilder/build.py:1` | Tool documentation | Update prose if renaming the tool's displayed description; preserve `.gspeak` and internal `gs_*` naming. |
| `tools/kitbuilder/gs_kits/common.py:1,346` | Kit-builder documentation/default author metadata | The default author and docstring can appear in generated kit metadata. Treat as bundled/content-facing data; update only under explicit content scope, otherwise preserve and record as an exception. |
| `tools/kitbuilder/gs_kits/melodic.py:122,261` | Bundled/generated kit credits | Preserve under the repository's bundled-content rule unless B03 explicitly includes content regeneration. |
| `scripts/starter_kits/kits2.py:85,103,124,145,197` | Bundled/generated kit credits/descriptions | Preserve under the bundled-content rule; these are kit metadata, not app UI strings. |
| `scripts/starter_kits/comedy.py:119,124,140` | Bundled/generated kit credits | Preserve under the bundled-content rule. |
| `scripts/starter_kits/demogorgon.py:133` | Bundled/generated kit credit | Preserve under the bundled-content rule. |
| `assets/kits/CREDITS.md:13,16-19,24` | Bundled kit credit documentation | Preserve; changing bundled content is explicitly out of scope for ordinary app rename work. |
| `assets/personas/session_qa.md:7,17` | Internal test/persona fixture content | Preserve fixture wording unless tests or product persona content are intentionally migrated; it is not runtime app display metadata. |
| `assets/brand/README.md:4` | Historical/brand guidance | Update only if B03 owns brand guidance; it explicitly documents the `.gspeak`/“Speak Kit” exceptions and should otherwise remain as historical context. |
| `assets/brand/app-icon/README.md:25,42` | Internal source path documentation | Keep `apps/ios/GuitarSpeak` source path under D42. |
| `scripts/fetch-rave-model.sh:3` | Internal tooling comment | Keep scene/tool terminology; update only if it is a user-facing download description. |

### Supplemental case-insensitive sweep

The exact task command intentionally matches only the three spellings named in B03. This supplemental command catches stable lower-case and hyphenated identifiers that must not be accidentally renamed:

```sh
rg -n -I -H -i 'guitar[ _-]?speak' src apps tools scripts assets README.md --glob '*' --glob '!**/build/**' --glob '!**/DerivedData/**'
```

It returned 148 lines; the following 15 lines were not in the exact 133-line result above:

| File and lines | Classification | Treatment / reason |
|---|---|---|
| `tools/kitbuilder/gs_kits/common.py:311,455`; `tools/kitbuilder/upgrade_manifest.py:56` | Serialized kit hash seed and `savedBy` metadata | Keep unchanged for format compatibility and stable kit IDs. |
| `scripts/starter_kits/demogorgon.py:136`; `src/app/PackStore.cpp:595` | Serialized `savedBy` metadata | Keep unchanged for old/new kit compatibility. |
| `src/app/StandaloneApp.cpp:112-115,123-124,132`; `src/app/TalkDemo.cpp:78`; `src/app/TalkDemo.h:26` | Internal developer environment variables and comments | Keep `GUITAR_SPEAK_*` controls under D42; update only executable/path prose if required for the renamed app. |
| `assets/brand/README.md:31` | Approved tagline content | Keep the approved “make your guitar speak” tagline; it is brand language, not the product name. |
| `assets/personas/session_qa.md:28` | Internal persona/fixture prose | Keep; “the guitar speaks” describes behavior, not product identity. |

### Product configuration and persistence map

| Surface | Current value/reference | B03 destination |
|---|---|---|
| Mac standalone/AU product name | `src/app/CMakeLists.txt:3`, `GUITAR_DSP_PRODUCT_NAME = Guitar Speak` | `Guitar Speech` |
| Mac base bundle ID | `src/app/CMakeLists.txt:21`, `com.toddbfisher.guitarspeak` | `com.toddbfisher.guitarspeech` |
| iOS JUCE standalone bundle ID | `src/app/CMakeLists.txt:10`, `com.toddbfisher.guitarspeak.plugin` | `com.toddbfisher.guitarspeech` |
| iOS AUv3 extension bundle ID | Current CMake format set has no separate old literal in this grep | `com.toddbfisher.guitarspeech.auv3`; implementation must ensure the extension, not the standalone app, receives this child ID. |
| Mac AUv2 component bundle ID | No current old literal surfaced separately; it is an approved new identity | `com.toddbfisher.guitarspeech.component` for development/direct-download builds only. |
| SwiftUI lab bundle ID | `project.pbxproj:205,237`, `com.toddbfisher.guitarspeak.ios` | `com.toddbfisher.guitarspeech.lab` |
| SwiftUI lab display name | `project.pbxproj:191,223`, `Guitar Speak` | `GS Lab` |
| AU identity codes | CMake `TdBF` / `GtSp` (not matched by old-name grep) | Unchanged: D40. |
| Mac Application Support | `AppPreferences`, `PackStore`, `PluginProcessor` literals under `Guitar Speak` | One product-name-derived `Guitar Speech` folder constant. D42 explicitly requires no migration code and no compatibility lookup: the old folder is manually moved once with `mv ~/Library/Application\\ Support/Guitar\\ Speak ~/Library/Application\\ Support/Guitar\\ Speech`; losing old data is acceptable. |
| Mac logs | `PluginLogger` subdirectory/name root `Guitar Speak` | `Guitar Speech`, using the same product-name source. |
| Mac prerender cache | `PrerenderCache` Application Support child `Guitar Speak` | `Guitar Speech`, using the same product-name source. |
| Mac recordings | `CaptureBar` child `Guitar Speak/Recordings` | `Guitar Speech/Recordings`, using the same product-name source. |
| Mac AU install path | README example and CMake post-build path derived from product name | Install as `Guitar Speech.component`; remove old `Guitar Speak.component` and print rescan note. |

## Recommendation

Use this inventory as the scope boundary for `gds-008`:

1. Introduce one shared product-name/path source and route Mac Application Support, logs, caches, recordings, songs, and kit storage through it.
2. Change shipped display text, permission strings, document display names, README text, iPhone status/errors, and product metadata to Guitar Speech; set the lab display name and ID to GS Lab / `com.toddbfisher.guitarspeech.lab`.
3. Change only the approved bundle IDs. Keep `TdBF`/`GtSp`, `.gspeak`, “Speak Kit”, the compatible document UTI, and all source/target/class/file/scheme identifiers covered by D40/D42/D44.
4. Make the install step remove the old component path before installing the new component and print the Logic rescan instruction. Do not add automatic data migration: B03/D42 require only the documented one-time manual `mv`, with no old-folder fallback or compatibility migration.
5. Add the planned grep/name check with an explicit allow-list for historical docs, this plan, comments explaining the rename, compatibility identifiers, and bundled kit/persona content that the repository rules exclude from this app-only change.

The inventory itself does not justify changing bundled kit credits or renaming source folders/targets. Those should be separate, intentional changes if Todd later decides they belong in B03 rather than F06/content work.

### Explicit F06 handoff

F06 owns the following internal names and identifiers; `gds-008` must leave them unchanged while changing display text, approved bundle IDs, and user-data/install paths:

- Source/project structure: `apps/ios/GuitarSpeak/`, `GuitarSpeak.xcodeproj`, `GuitarSpeak.xcscheme`, `GuitarSpeak/` source-folder references, and source file names such as `GuitarSpeakApp.swift`.
- CMake and Xcode internals: `guitar_dsp_*` targets, CMake/Xcode project and target names, product filenames, blueprint identifiers, scheme identifiers, and the `GuitarSpeak` target/product references in `project.pbxproj`.
- C++ and Swift symbols: `GuitarSpeakStandaloneApp`, `GuitarSpeakApp`, and related `GuitarSpeak` class/type names.
- Persistence/schema internals: the XML root `GuitarSpeakPrefs`, compatible document UTI `com.toddbfisher.guitarspeak.kit`, and other serialized format identifiers.
- Developer controls: `GUITAR_SPEAK_*` environment variables, including the kit/talk demo controls, plus internal demo executable and source/target names.

Stable serialized `savedBy` values and kit hash seeds remain compatibility identifiers. Bundled kit credits, persona fixtures, taglines, and historical brand text remain content-scope decisions. The report's repository inventory also found these tool/content references and classifies them as out of scope rather than rename work.

This card changed no product code, application configuration, existing documentation, installed apps, user data, bundled content, or source plan. It created only this research report (plus factory task bookkeeping) for the later implementation card.

## Sources

- `docs/plans/B03-rename-in-code.md` — approved B03 goal, decisions D26/D40/D42/D44, tasks, scope, and acceptance criteria.
- `AGENTS.md` — local delivery rules, bundled-content restriction, and internal-name/F06 boundary.
- Current local `main` at `c69107cff0c710394b733b92dbdefee92ebb6b0a`.
- Exact inventory command shown in Summary; it produced 133 matching lines in 43 files.
- `src/app/CMakeLists.txt` — current product name, bundle IDs, AU codes, permission text, and install-related product-name source.
- `src/ai/AppPreferences.cpp`, `src/util/PluginLogger.cpp`, `src/audio/PrerenderCache.cpp`, `src/app/PackStore.cpp`, `src/app/PluginProcessor.h`, and `src/app/CaptureBar.cpp` — current persistence, logging, cache, kit, song, and recording paths.
- `apps/ios/GuitarSpeak/GuitarSpeak.xcodeproj/project.pbxproj` — current SwiftUI display name, permission text, and bundle ID.
- `src/app/GSpeakDocumentType.plist` — current `.gspeak` document display labels and UTI.
- Supplemental case-insensitive sweep shown above — stable serialized kit identifiers, developer controls, brand tagline, and persona prose.

## Open questions

None for the inventory. The implementation agent should verify which Xcode target owns each duplicated display/permission setting before editing, and should keep the allow-list aligned with the final name-check design.
