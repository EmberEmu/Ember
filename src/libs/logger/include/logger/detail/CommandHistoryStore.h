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

} // detail, log, ember