#pragma once

// The fake is a test-only shared library and never loads the real SDK.
#if defined(_WIN32)
#  if defined(fake_sony_sdk_EXPORTS)
#    define FAKE_SONY_API __declspec(dllexport)
#  else
#    define FAKE_SONY_API __declspec(dllimport)
#  endif
#else
#  define FAKE_SONY_API __attribute__((visibility("default")))
#endif
