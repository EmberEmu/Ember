/*
 * Copyright (c) 2021 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <chrono>

namespace ember::utility {

/* 
 * This is intended to be used to allow for easier unit testing of functions
 * that use std::chrono clocks but need to be able to set fixed points during tests.
 */
template<typename ClockType>
class ClockBase {
public:
	[[nodiscard]] virtual std::chrono::time_point<ClockType> now() const = 0;
	virtual ~ClockBase() = default;
};

using SystemClockBase = ClockBase<std::chrono::system_clock>;
using SteadyClockBase = ClockBase<std::chrono::steady_clock>;

template<typename ClockType>
class Clock final : public ClockBase<ClockType> {
public:
	[[nodiscard]] std::chrono::time_point<ClockType> now() const override {
		return ClockType::now();
	}
};

using SystemClock = Clock<std::chrono::system_clock>;
using SteadyClock = Clock<std::chrono::steady_clock>;

} // utility, ember