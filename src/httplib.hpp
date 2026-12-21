// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// cpp-httplib, which the SDK carries with it (`third_party/`), for the two servers of the
// standalone form. Its warnings are not ours to fix, so they are switched off around it.

#pragma once

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#include <httplib/httplib.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
