// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Where log lines go: the function the engine installed, once it has.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace neurotrader::detail {

using LogSink = void (*)(std::uint32_t level, const std::uint8_t *target, std::size_t target_len,
                         const std::uint8_t *message, std::size_t message_len);

// False if a sink was installed before. The first one stays.
bool install_log_sink(LogSink sink) noexcept;

void write_log(std::uint32_t level, std::string_view target, std::string_view message) noexcept;

// The target of every line an algorithm writes. The engine filters its log by target, and
// this is the one it keeps for algorithms.
inline constexpr std::string_view algorithm_target = "ALGORITHM";

} // namespace neurotrader::detail
