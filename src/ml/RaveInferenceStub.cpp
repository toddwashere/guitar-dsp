// iOS stand-in for RaveInference (built instead of RaveInference.cpp when
// GUITAR_DSP_IOS is on, so the ONNX Runtime macOS dylib isn't needed). Scene 5
// (RAVE voice) reports "unavailable"; on iPhone it will move to Core AI (design
// doc §5, Q4). Same interface, so RaveSynthesizer builds unchanged.
#include "ml/RaveInference.h"

namespace Ort { class Env {}; class Session {}; }

namespace guitar_dsp::ml {

RaveInference::RaveInference() { status_.store(RaveStatus::Unavailable, std::memory_order_release); }
RaveInference::~RaveInference() = default;

void RaveInference::loadModel(const std::string&) {
    std::lock_guard<std::mutex> lock(errMx_);
    lastError_ = "The RAVE voice isn't built in this version (needs GUITAR_DSP_RAVE=ON on a Mac).";
    status_.store(RaveStatus::Unavailable, std::memory_order_release);
}

std::string RaveInference::lastError() const {
    std::lock_guard<std::mutex> lock(errMx_);
    return lastError_;
}

bool RaveInference::process(const float*, float*, std::size_t) noexcept { return false; }

} // namespace guitar_dsp::ml
