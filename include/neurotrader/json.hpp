// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The JSON value that parameters and saved state are written in.
//
// It is nlohmann/json, which the SDK carries with it (`third_party/`). The warnings of that
// header are not the author's to fix, so they are switched off around it.

#pragma once

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "neurotrader/third_party/nlohmann/json.hpp"

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace neurotrader {

using Json = nlohmann::json;

} // namespace neurotrader
