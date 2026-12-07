/*
 * Copyright (c) 2024 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <ostream>
#include <utility>

namespace ember::ports::upnp {

struct ErrorCode {
	enum {
		success                    = 0x00,
		network_failure            = 0x01,
		soap_arguments_mismatch    = 0x02,
		soap_missing_uri           = 0x03,
		soap_no_arguments          = 0x04,
		invalid_mapping_arg        = 0x05,
		operation_aborted          = 0x06,
		http_bad_response          = 0x80,
		http_bad_headers           = 0x81,
		http_not_ok                = 0x82,
		http_header_field_awol     = 0x83,
	} val_;

	ErrorCode(decltype(val_) value) : val_(value) {}

	explicit operator bool() {
		return val_ != ErrorCode::success;
	}

	friend std::ostream& operator<< (std::ostream& os, const ErrorCode& ec) {
		return os << ec.val_;
	}

	constexpr int value() const {
		return val_;
	}

	std::string_view what() const {
		switch(val_) {
			case ErrorCode::success:
				return "success";
			case ErrorCode::network_failure:
				return "network_failure";
			case ErrorCode::soap_arguments_mismatch:
				return "soap_arguments_mismatch";
			case ErrorCode::soap_missing_uri:
				return "soap_missing_uri";
			case ErrorCode::soap_no_arguments:
				return "soap_no_arguments";
			case ErrorCode::invalid_mapping_arg:
				return "invalid_mapping_arg";
			case ErrorCode::operation_aborted:
				return "operation_aborted";
			case ErrorCode::http_bad_response:
				return "http_bad_response";
			case ErrorCode::http_bad_headers:
				return "http_bad_headers";
			case ErrorCode::http_not_ok:
				return "http_not_ok";
			case ErrorCode::http_header_field_awol:
				return "http_header_field_awol";
		}

		std::unreachable();
	}
};

inline bool operator==(const ErrorCode& lhs, const ErrorCode& rhs) {
	return lhs.value() == rhs.value();
}

inline bool operator!=(const ErrorCode& lhs, const ErrorCode& rhs) {
	return !(lhs == rhs);
}

} // upnp, ports, ember