#pragma once

/* The distributable build omits diagnostics at compile time. Keep the
 * native hunt, content checks, collision queries and combat effects active. */
#ifndef PATCHOULI_PLAYER
#define PATCHOULI_PLAYER 0
#endif
#if PATCHOULI_PLAYER
#if PATCHOULI_DIAGNOSTICS || defined(PATCHOULI_MISSION_TEST) || !PATCHOULI_NATIVE_MISSION
#error "Player builds require the native mission and prohibit diagnostic/test modes"
#endif
/* Keep format/type checks, never evaluate log arguments or call the SDK. */
#define PW_LOG(ctx, ...) ((void)sizeof(((ctx)->log(__VA_ARGS__), 0)))
#define PW_DEV(...) ((void)0)
#else
#define PW_LOG(ctx, ...) ((ctx)->log(__VA_ARGS__))
#define PW_DEV(...) __VA_ARGS__
#endif
