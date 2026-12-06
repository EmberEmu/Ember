/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <logger/detail/CommandHistoryStore.h>
#include <logger/detail/CommandHistory.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <fstream>

namespace ember::log::detail {

CommandHistoryStore::CommandHistoryStore(std::filesystem::path path, CommandHistory& history)
	: path_(std::move(path))
	, history_(history)
	, appended_(0) {
	restore();

	if(!open_append()) {
		throw std::runtime_error("Unable to open command history file");
	}
}

void CommandHistoryStore::restore() {
	std::ifstream in(path_, std::ios::binary);
	std::string line;
	std::size_t inserted = 0;

	while(std::getline(in, line)) {
		if(in.eof()) {
			break;
		}

		if(!line.empty() && line.back() == '\r') {
			line.pop_back();
		}

		if(!line.empty()) {
			history_.insert(std::move(line));
			++inserted;
			line.clear(); // reset to known state
		}
	}

	in.close();

	if(inserted > history_.capacity() * 2) {
		compact();
	}
}

bool CommandHistoryStore::open_append() {
	if(out_.is_open()) {
		return true;
	}

	out_.clear();
	out_.open(path_, std::ios::binary | std::ios::app);
	return out_.is_open();
}

void CommandHistoryStore::insert(std::string command) {
	if(!history_.insert(command)) {
		return;
	}

	if(!out_.is_open()) {
		open_append();
	}

	if(out_) {
		out_ << command << '\n' << std::flush;
	} else {
		return;
	}

	// once the file has reached double the history capacity, we'll
	// rewrite the history file to remove the excess command entries
	if(++appended_ >= history_.capacity()) {
		compact();
		appended_ = 0;
	}
}

void CommandHistoryStore::compact() {
	out_.close();
	save_history();
	out_.clear();
	open_append();
}

bool CommandHistoryStore::save_history() const {
	std::filesystem::path tmp = path_;
	tmp += ".tmp";

	std::ofstream out(tmp, std::ios::binary | std::ios::trunc);

	for(const auto& entry : history_) {
		out << entry << '\n';
	}

	out.flush();

	if(!out) {
		std::error_code ignored;
		std::filesystem::remove(tmp, ignored);
		return false;
	}

	std::error_code ec;
	std::filesystem::rename(tmp, path_, ec);

	if(ec) {
		std::filesystem::remove(tmp, ec);
		return false;
	}

	return true;
}

} // detail, log, ember