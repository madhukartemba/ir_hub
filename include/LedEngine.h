#pragma once

// Include PixelEngine through this header, never <PixelEngine.h> directly.
//
// PixelEngine calls std::sinf, which libstdc++ only declares from GCC 14. The
// ESP8266 toolchain ships GCC 10.3, so bring the C function into std first.
// Drop this once PixelEngine uses std::sin / sinf.
#include <math.h>

#include <cmath>

namespace std {
using ::sinf;
}  // namespace std

#include <PixelEngine.h>
