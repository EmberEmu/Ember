/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>
#include <cstddef>

namespace ember::log::detail {

class CommandHistory;

class CommandHistoryStore final {
public:
	enum class Result {
		success,
		open_error,
		stream_error,
		compaction_error
	};

	std::filesystem::path path_;
	CommandHistory& history_;
	std::size_t appended_;
	std::ofstream out_;

	bool open_append();
	bool restore();
	bool compact();
	bool save_history() const;

public:
	CommandHistoryStore(std::filesystem::path path, CommandHistory& history);
	Result insert(std::string command);
};

constexpr std::string_view to_string(CommandHistoryStore::Result result) {
	using enum CommandHistoryStore::Result;

	switch(result) {
		case success:
			return "success";
		case open_error:
			return "could not open history file";
		case stream_error:
			return "could not write to history file";
		case compaction_error:
			return "could not compact history file";
	}

	std::unreachable();
}

} // detail, log, ember