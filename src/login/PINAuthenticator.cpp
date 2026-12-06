/*
 * Copyright (c) 2016 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "PINAuthenticator.h"
#include <shared/utility/xoroshiro128plus.h>
#include <shared/utility/polyfill/inplace_vector>
#include <boost/assert.hpp>
#include <botan/base32.h>
#include <botan/hash.h>
#include <gsl/narrow>
#include <algorithm>
#include <bit>
#include <format>
#include <utility>
#include <cstddef>
#include <ctime>

namespace ember {

PINAuthenticator::PINAuthenticator(const std::uint32_t seed) {
	remap_pin_grid(seed);
}

/*
 * Converts a PIN such as '16785' into an array of bytes
 * {1, 6, 7, 8, 5} used during the hashing process.
 */
void PINAuthenticator::pin_to_bytes(std::uint32_t pin) {
	pin_bytes_.clear();

	while(pin != 0) {
		if(pin_bytes_.size() == pin_bytes_.capacity()) {
			throw std::invalid_argument("Provided PIN was too long");	
		}
	
#if __has_include(<inplace_vector>) // todo, temporary until supported compiler versions are bumped
		pin_bytes_.unchecked_emplace_back(pin % 10);
#else
		pin_bytes_.emplace_back(pin % 10);
#endif
		pin /= 10;
	}
	
	if(pin_bytes_.size() < min_pin_length) {
		throw std::invalid_argument("Provided PIN was too short");
	}

	std::ranges::reverse(pin_bytes_);
}

/* 
 * The client uses the grid seed to remap the numpad layout.
 * The server must use the seed to generate the same layout as the
 * client in order to calculate the expected input sequence from the
 * client. For example, if the user's PIN is '123' and the pad layout is
 * '0, 4, 1, 6, 2, 3' then the expected input sequence becomes '245'.
 * 
 * inverted_grid is used to enable O(1) lookups rather than needing to
 * scan the entire grid for every PIN digit.
 */
void PINAuthenticator::remap_pin_grid(std::uint32_t grid_seed) {
	std::array<std::uint8_t, grid_size> grid { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };

	for(std::size_t i = grid.size(), j = 0; i > 0; --i, ++j) {
		const auto remainder = grid_seed % i;
		grid_seed /= i;
		remapped_grid[j] = grid[remainder];

		for(std::size_t k = remainder; k < i - 1; ++k) {
			grid[k] = grid[k + 1];
		}
	}

	for(std::size_t i = 0u; i < remapped_grid.size(); ++i) {
		inverted_grid[remapped_grid[i]] = gsl::narrow_cast<std::uint8_t>(i);
	}
}

/* 
 * Takes the user's PIN and the remapped grid to figure out the expected
 * input sequence. That is, calculate the indices of the buttons that the user
 * will press on the game's numpad.
 */
void PINAuthenticator::remap_pin() {
	for(auto& pin_byte : pin_bytes_) {
		pin_byte = inverted_grid[pin_byte];
	}
}

/*
 * Converts the PIN bytes into ASCII values by simply adding 0x30.
 * Mutates the original bytes rather than creating a copy for efficiency.
 * The client processes the digits as ASCII, so we must do the same.
 */
void PINAuthenticator::pin_to_ascii() {
	std::ranges::transform(pin_bytes_, pin_bytes_.begin(), [](auto pin_byte) {
		return pin_byte += 0x30;
	});
}

auto PINAuthenticator::calculate_hash(const std::span<const std::uint8_t, salt_length> server_salt,
                                      const std::span<const std::uint8_t, salt_length> client_salt,
                                      const std::uint32_t pin) -> std::array<std::uint8_t, hash_sizes::sha160> {
	pin_to_bytes(pin); // convert to byte array
	remap_pin();       // calculate the expected input sequence
	pin_to_ascii();

	// x = H(client_salt | H(server_salt | ascii(pin_bytes)))
	std::array<std::uint8_t, hash_sizes::sha160> hash;
	BOTAN_REUSE auto hasher = Botan::HashFunction::create_or_throw("SHA-1");
	BOOST_ASSERT_MSG(hasher->output_length() == hash.size(), "Bad hash size");
	hasher->update(server_salt);
	hasher->update(pin_bytes_);
	hasher->final(hash);

	hasher->update(client_salt);
	hasher->update(hash);
	hasher->final(hash);
	return hash;
}

bool PINAuthenticator::validate_pin(const std::span<const std::uint8_t, salt_length> server_salt,
									const std::span<const std::uint8_t, salt_length> client_salt,
									const std::span<const std::uint8_t> client_hash,
                                    const std::uint32_t pin) {
	const auto& hash = calculate_hash(server_salt, client_salt, pin);
	return std::ranges::equal(hash, client_hash);
}

std::uint32_t PINAuthenticator::generate_totp_pin(const std::string_view secret,
                                                  const int interval,
                                                  const utility::SystemClockBase& clock) {
	PreparedAuthenticator prepared(secret, clock);
	return prepared.generate_totp_pin(interval);
}

/*
 * Random number used by the client to 'randomise' the numpad layout.
 * We use this later on to remap our input grid to match that of the client.
 */
std::uint32_t PINAuthenticator::generate_seed() {
	return gsl::narrow_cast<std::uint32_t>(rng::xorshift::next());
}

/* 
 * Returns a completely random 16-byte salt used during hashing
 */
auto PINAuthenticator::generate_salt() -> std::array<std::uint8_t, salt_length> {
	std::array<std::uint8_t, salt_length> server_salt;
	std::ranges::generate(server_salt, generate_seed);
	return server_salt;
}

auto PINAuthenticator::prepare(std::string_view secret, const utility::SystemClockBase& clock) -> PreparedAuthenticator {
	return PreparedAuthenticator(secret, clock);
}

PINAuthenticator::PreparedAuthenticator::PreparedAuthenticator(std::string_view secret, const utility::SystemClockBase& clock)
	: clock(clock)
	, hmac(Botan::MessageAuthenticationCode::create_or_throw("HMAC(SHA-1)")) {
	BOOST_ASSERT_MSG(hmac->output_length() == hash_sizes::sha160, "Bad hash size");

	std::inplace_vector<std::uint8_t, key_length> buffer(
		Botan::base32_decode_max_output(secret.size())
	);

	const auto key_size = Botan::base32_decode(buffer.data(), secret);
	const std::span decoded_key(buffer.data(), key_size);
	hmac->set_key(decoded_key);
}

std::uint32_t PINAuthenticator::PreparedAuthenticator::generate_totp_pin(int interval) const {
	BOOST_ASSERT_MSG(hmac->has_keying_material(), "Missing HMAC key");

	// not guaranteed by the standard to be the UNIX epoch but it is on all supported platforms
	const auto time = clock.now();
	const auto now = std::chrono::time_point_cast<std::chrono::seconds>(time).time_since_epoch().count();
	const auto step = static_cast<std::uint64_t>(now / 30) + interval;

	std::array<std::uint8_t, hash_sizes::sha160> hmac_result;
	hmac->update_be(step);
	hmac->final(hmac_result);

	const unsigned int offset = hmac_result[19] & 0xF;
	std::uint32_t pin =
		(hmac_result[offset] & 0x7f)     << 24 |
		(hmac_result[offset + 1] & 0xff) << 16 |
		(hmac_result[offset + 2] & 0xff) << 8 |
		(hmac_result[offset + 3] & 0xff);

	pin &= 0x7FFFFFFF;
	pin %= 1000000;
	return pin;
}

} // ember