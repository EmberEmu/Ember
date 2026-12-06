/*
 * Copyright (c) 2016 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <shared/utility/Clock.h>
#include <shared/utility/HashDefines.h>
#include <shared/utility/polyfill/inplace_vector>
#include <botan/mac.h>
#include <array>
#include <memory>
#include <span>
#include <string_view>
#include <cstdint>

namespace ember {

class PINAuthenticator final {
public:
	static constexpr auto min_pin_length =  4u;
	static constexpr auto max_pin_length = 10u;
	static constexpr auto grid_size      = 10u;
	static constexpr auto key_length     = 10u;
	static constexpr auto salt_length    = 16u;

private:
	std::array<std::uint8_t, grid_size> remapped_grid;
	std::array<std::uint8_t, grid_size> inverted_grid;
	std::inplace_vector<std::uint8_t, max_pin_length> pin_bytes_;

	void pin_to_ascii();
	void remap_pin_grid(std::uint32_t seed);
	void pin_to_bytes(std::uint32_t pin);
	void remap_pin();

public:
	class PreparedAuthenticator {
		const utility::SystemClockBase& clock;
		std::unique_ptr<Botan::MessageAuthenticationCode> hmac;

	public:
		explicit PreparedAuthenticator(std::string_view secret, const utility::SystemClockBase& clock);

		std::uint32_t generate_totp_pin(int interval) const;
	};

	explicit PINAuthenticator(std::uint32_t seed);

	std::array<std::uint8_t, hash_sizes::sha160> calculate_hash(std::span<const std::uint8_t, salt_length> server_salt,
							                                    std::span<const std::uint8_t, salt_length> client_salt,
	                                                            std::uint32_t pin);

	bool validate_pin(std::span<const std::uint8_t, salt_length> server_salt,
					  std::span<const std::uint8_t, salt_length> client_salt,
	                  std::span<const std::uint8_t> hash,
	                  std::uint32_t pin);

	static PreparedAuthenticator prepare(std::string_view secret,
	                                     const utility::SystemClockBase& clock = utility::SystemClock());

	static std::array<std::uint8_t, salt_length> generate_salt();
	static std::uint32_t generate_seed();
	static std::uint32_t generate_totp_pin(std::string_view secret,
	                                       int interval,
	                                       const utility::SystemClockBase& clock = utility::SystemClock());
};

} // ember