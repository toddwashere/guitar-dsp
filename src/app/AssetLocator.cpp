#include "AssetLocator.h"

#include <juce_core/juce_core.h>

#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>

namespace guitar_dsp {

namespace fs = std::filesystem;

std::string AssetLocator::assetsRoot() {
    if (const char* env = std::getenv("GUITAR_DSP_ASSETS_DIR")) {
        if (fs::exists(env)) return env;
    }

    // The bundle that CONTAINS THIS CODE — works for both the standalone .app
    // and the AU .component. currentApplicationFile would return the HOST app
    // (e.g. Logic) when we're loaded as a plugin, so use dladdr to find our own
    // binary, then its bundle's Resources/assets.
    //   dli_fname = <Bundle>/Contents/MacOS/<binary>
    //   -> <Bundle>/Contents/Resources/assets
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&AssetLocator::assetsRoot), &info) != 0
            && info.dli_fname != nullptr) {
        const fs::path bin(info.dli_fname);
        const auto resources = bin.parent_path().parent_path() / "Resources" / "assets";
        std::error_code ec;
        if (fs::is_directory(resources, ec))
            return resources.string();
        // iOS bundles are flat: <App>.app/<binary> with assets/ beside it. The AUv3
        // extension lives at <App>.app/PlugIns/<Ext>.appex/<binary> and reads the
        // containing app's assets/ (shipped once, not copied into the extension).
        const auto flat = bin.parent_path() / "assets";
        if (fs::is_directory(flat, ec))
            return flat.string();
        const auto containingApp = bin.parent_path().parent_path().parent_path() / "assets";
        if (bin.parent_path().extension() == ".appex" && fs::is_directory(containingApp, ec))
            return containingApp.string();
    }

    auto appFile = juce::File::getSpecialLocation(
        juce::File::currentApplicationFile);
    auto bundleResources = appFile.getChildFile("Contents/Resources/assets");
    if (bundleResources.isDirectory())
        return bundleResources.getFullPathName().toStdString();

    // Walk up from CWD looking for an `assets/` directory (tests, dev runs).
    auto p = fs::current_path();
    for (int i = 0; i < 6; ++i) {
        auto candidate = p / "assets";
        if (fs::exists(candidate)) return candidate.string();
        p = p.parent_path();
    }
    return {};
}

std::string AssetLocator::scenesDirectory() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    return (fs::path(root) / "scenes").string();
}

std::string AssetLocator::kitsDirectory() {
    const auto root = assetsRoot();
    return root.empty() ? std::string() : root + "/kits";
}

std::string AssetLocator::demoTakeDirectory() {
    const auto root = assetsRoot();
    return root.empty() ? std::string() : root + "/demo/riff";
}

std::string AssetLocator::midiDirectory() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    return (fs::path(root) / "midi").string();
}

std::string AssetLocator::ttsDirectory() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    return (fs::path(root) / "tts").string();
}

std::string AssetLocator::vocalGuitarClipsDirectory() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    return (fs::path(root) / "clips" / "vocal-guitar").string();
}

std::string AssetLocator::piperBinaryPath() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    const auto p = (fs::path(root) / "piper" / "piper").string();
    return fs::exists(p) ? p : std::string{};
}

std::string AssetLocator::espeakBinaryPath() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    const auto p = (fs::path(root) / "piper" / "espeak-ng").string();
    return fs::exists(p) ? p : std::string{};
}

std::string AssetLocator::defaultPiperVoicePath() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    const auto p = (fs::path(root) / "piper" / "voices" / "en_US-amy-medium.onnx").string();
    return fs::exists(p) ? p : std::string{};
}

std::string AssetLocator::whisperModelPath() {
    const auto root = assetsRoot();
    if (root.empty()) return {};
    // The whisper/ directory is a SIBLING of assets/ in the bundle, not a
    // child — the build's POST_BUILD copy step puts each into its own slot
    // under Contents/Resources/. Walk up one level from assetsRoot to find it.
    const auto resources = fs::path(root).parent_path();
    return (resources / "whisper" / "ggml-base.en.bin").string();
}

std::string AssetLocator::resolveRelativePath(const std::string& relPath) {
    if (relPath.empty()) return {};
    const auto root = assetsRoot();
    if (root.empty()) return {};
    // If relPath starts with "assets/", strip it (the caller's scene JSON
    // commonly writes paths as "assets/clips/gspeak/foo.gspeak"; assetsRoot()
    // already returns ".../assets", so a literal join would double the prefix).
    const std::string stripped = (relPath.rfind("assets/", 0) == 0)
                                    ? relPath.substr(7)
                                    : relPath;
    return (fs::path(root) / stripped).string();
}

std::string AssetLocator::sourceAssetsRoot() {
    // Find the repo's source assets dir by walking up from the binary
    // location (dladdr), looking for an `assets/` directory that's a SIBLING
    // of a `build/` directory — that's the dev-build signature. Avoids
    // matching the bundle's internal Resources/assets/ (which sits inside
    // the build/ tree but doesn't have build/ as a sibling).
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&AssetLocator::sourceAssetsRoot), &info) == 0
            || info.dli_fname == nullptr)
        return {};
    auto p = fs::path(info.dli_fname).parent_path();
    for (int i = 0; i < 12; ++i) {
        std::error_code ec;
        const auto assets = p / "assets";
        const auto build  = p / "build";
        if (fs::is_directory(assets, ec) && fs::is_directory(build, ec))
            return assets.string();
        if (p == p.parent_path()) break;  // hit filesystem root
        p = p.parent_path();
    }
    return {};
}

std::string AssetLocator::resolveSourceRelativePath(const std::string& relPath) {
    if (relPath.empty()) return {};
    const auto root = sourceAssetsRoot();
    if (root.empty()) return {};
    const std::string stripped = (relPath.rfind("assets/", 0) == 0)
                                    ? relPath.substr(7)
                                    : relPath;
    return (fs::path(root) / stripped).string();
}

std::string AssetLocator::resolveForRead(const std::string& relPath) {
    auto src = resolveSourceRelativePath(relPath);
    if (!src.empty()) {
        std::error_code ec;
        if (fs::exists(src, ec))
            return src;
    }
    return resolveRelativePath(relPath);
}

} // namespace guitar_dsp
