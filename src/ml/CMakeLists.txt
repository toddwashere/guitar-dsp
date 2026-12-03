if(NOT GUITAR_DSP_USE_ONNX)
    # iPhone, or GUITAR_DSP_RAVE=OFF: no ONNX Runtime. Scene 5 reports "unavailable".
    add_library(guitar_dsp_ml STATIC RaveInferenceStub.cpp)
    target_include_directories(guitar_dsp_ml PUBLIC ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(guitar_dsp_ml PUBLIC juce::juce_core)
else()
add_library(guitar_dsp_ml STATIC
    RaveInference.cpp
)
target_include_directories(guitar_dsp_ml PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(guitar_dsp_ml PUBLIC
    onnxruntime::onnxruntime
    juce::juce_core
)
endif()
target_compile_features(guitar_dsp_ml PUBLIC cxx_std_20)
