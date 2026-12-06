#pragma once
// C entry points of AppleLlmBridge.swift (Apple's on-device model). Apple only.
#include <cstdint>

extern "C" {
// 0 available, 1 device not eligible, 2 Apple Intelligence off, 3 model not ready, 4 system too old, 5 other.
int32_t gs_apple_llm_availability(void);
// Blocking answer; returns malloc'd UTF-8 (free with gs_apple_llm_free); *isError = 1 for an error message.
char* gs_apple_llm_respond(const char* instructions, const char* prompt, double timeoutSeconds,
                           int32_t (*isCancelled)(void*), void* ctx, int32_t* isError);
void gs_apple_llm_free(char*);
}
