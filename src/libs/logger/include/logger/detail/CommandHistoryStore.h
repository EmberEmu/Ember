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
	std::filesystem::path path_;
	CommandHistory& history_;
	std::size_t appended_;
	std::ofstream out_;

	bool open_append();
	void restore();
	void compact();
	bool save_history() const;

public:
	CommandHistoryStore(std::filesystem::path path, CommandHistory& history);
	void insert(std::string command);
};

} // detail, log, ember