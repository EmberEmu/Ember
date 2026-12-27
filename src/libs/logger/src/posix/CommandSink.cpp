/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <logger/Exception.h>
#include <logger/Utility.h>
#include <logger/posix/CommandSink.h>
#include <logger/detail/PlatformColour.h>
#include <boost/algorithm/string/trim.hpp>
#include <boost/container/small_vector.hpp>
#include <array>
#include <algorithm>
#include <format>
#include <ostream>
#include <stdexcept>
#include <cctype>
#include <cstdio>

namespace ember::log::posix {

constexpr std::string_view ansi_reset   = "\x1b[0m";      // clears all attributes
constexpr std::string_view ansi_erase   = "\033[K";       // erase to end of line
constexpr std::string_view cursor_reset = "\033]112\007";
constexpr std::string_view sync_begin   = "\x1b[?2026h";  // DECSET 2026
constexpr std::string_view sync_end     = "\x1b[?2026l";  // DECSET 2026

CommandSink::CommandSink(CommandSinkOptions config)
	: log::CommandSink(std::string(sink_name), config.severity, config.filter)
	, config_(std::move(config))
	, prefix_pad_(detail::generate_prefix_padding(config_.prefix_width)) {
	if(config_.history) {
		cmd_history_store_ = std::make_unique<CommandHistoryStore>(
			config_.hist_path, cmd_history_
		);
	}

	const auto [rows, _] = terminal_.get_size();
	terminal_.set_log_region(rows);

	apply_theme();

	input_reader_ = std::jthread([this](auto stop_token) {
		redraw_prompt(true);
		read_console_input(stop_token);
	});
}

CommandSink::~CommandSink() {
	stop();

	if(input_reader_.joinable()) {
		input_reader_.join();
	}

	reset_theme();
}

void CommandSink::stop() {
	input_reader_.request_stop();
	terminal_.wake();
}

bool CommandSink::should_log(Severity severity, Filter type) const {
	return this->severity() <= severity && !(this->filter() & type);
}

void CommandSink::batch_write(std::span<const std::tuple<RecordDetail, std::string_view, std::string>> records) {
	const auto filter_match = [&](const auto& entry) {
		const auto& detail = std::get<0>(entry);
		return should_log(detail.severity, detail.type);
	};

	if(std::ranges::none_of(records, filter_match)) {
		return;
	}

	[[indeterminate]] std::array<char, timestamp_buf_size> ts_buffer;
	const auto timestamp = generate_timestamp(ts_buffer);

	std::lock_guard guard(console_lock_);
	bool first = true;

	for(auto& [detail, prefix, data] : records) {
		if(!should_log(detail.severity, detail.type)) {
			continue;
		}

		if(!std::exchange(first, false)) {
			append("\n");
		}

		buffer_record(detail.severity, prefix, data, timestamp);
	}

	append_prompt();
	write_output(false);
}

void CommandSink::write(Severity severity, Filter type,	std::string_view prefix, std::string_view record, bool flush) {
	if(!should_log(severity, type)) {
		return;
	}

	[[indeterminate]] std::array<char, timestamp_buf_size> ts_buffer;
	const auto timestamp = generate_timestamp(ts_buffer);

	std::lock_guard guard(console_lock_);
	buffer_record(severity, prefix, record, timestamp);
	append_prompt();
	write_output(flush);
}

void CommandSink::write_output(bool flush) {
	terminal_.write(sync_begin);
	write_buffer(out_buf_, false);
	terminal_.write(sync_end);

	out_buf_.clear();

	if(out_buf_.capacity() > max_buf_size) [[unlikely]] {
		out_buf_.shrink_to_fit();
	}

	if(flush) {
		if(std::fflush(stdout) != 0) {
			throw exception("Unable to flush log record to console");
		}
	}
}

void CommandSink::append(std::string_view fragment) {
	out_buf_.insert(out_buf_.end(), fragment.begin(), fragment.end());
}

void CommandSink::append_style(std::string_view style) {
	if(config_.colours) {
		append(style);
	}
}

void CommandSink::buffer_record(Severity severity, std::string_view prefix, std::string_view record, std::string_view timestamp) {
	const std::string_view sevsv = severity_string(severity);
	const auto pad_sz = detail::calculate_prefix_padding(prefix, prefix_pad_);

	// hack, need to make newline handling more consistent rather than... this
	if(record.ends_with('\n')) {
		record.remove_suffix(1);
	}

	// calculate the precise size of the buffer in advance to avoid reallocations
	std::size_t buff_req_size
		= timestamp.size()
		+ prefix.size()
		+ pad_sz
		+ record.size()
		+ sevsv.size();

	const auto& theme = config_.theme;

	const auto prefix_style = severity_style(theme.prefix, severity);
	const auto tag_style = severity_style(theme.tag, severity);
	const auto text_style = severity_style(theme.text, severity);

	if(config_.colours) {
		if(!config_.no_background) {
			buff_req_size += theme.bg.size();
		}

		if(config_.timestamp) {
			buff_req_size += theme.timestamp.size();
		}

		buff_req_size += prefix_style.size();
		buff_req_size += tag_style.size();
		buff_req_size += text_style.size();
		buff_req_size += ansi_erase.size();
		buff_req_size += theme.reset.size();

		if(!config_.no_background) {
			buff_req_size += theme.bg.size();
		} else {
			buff_req_size += ansi_reset.size();
		}
	}

	const auto expected_size = out_buf_.size() + buff_req_size;

	// generate output
	if(config_.colours) [[likely]] {
		if(!config_.no_background) {
			append(theme.bg);
		}

		if(config_.timestamp) {
			append(theme.timestamp);
			append(timestamp);
		}

		append(prefix_style);
		append(prefix);
		append({ prefix_pad_.data(), pad_sz });
		append(tag_style);
		append(sevsv);
		append(text_style);
		append(record);
		append(ansi_erase);
		append(theme.reset);

		if(!config_.no_background) {
			append(theme.bg);
		} else {
			append(ansi_reset);
		}
	} else {
		append(timestamp);
		append(prefix);
		append({ prefix_pad_.data(), pad_sz });
		append(sevsv);
		append(record);
	}

	if(out_buf_.size() != expected_size) {
		out_buf_.clear();
		throw std::runtime_error("output buffer size calculation error");
	}
}

std::string_view CommandSink::generate_timestamp(std::span<char> buffer) {
	if(!config_.timestamp) {
		return {};
	}

	const auto curr_time = detail::current_time();
	const auto size = detail::put_time(curr_time, config_.timestamp_fmt, buffer);

	if(!size) [[unlikely]] {
		throw std::runtime_error("timestamp formatting failed");
	}

	if(size >= buffer.size()) [[unlikely]] {
		throw std::runtime_error("timestamp buffer out of space");
	}

	buffer[size] = ' '; // add a trailing space
	return { buffer.data(), size + 1 }; // we don't need the null terminator
}

void CommandSink::clear_line() {
	std::lock_guard guard(console_lock_);

	const auto [rows, _] = terminal_.get_size();
	terminal_.move_to(rows, 1);
	terminal_.clear_line();
}

std::string_view CommandSink::hint_substring() {
	if(const auto pos = hint_.find(command_); pos != std::string::npos) {
		return std::string_view(hint_).substr(pos + command_.length());
	}

	return {};
}

void CommandSink::redraw_prompt(bool lock_console) {
	const auto draw = [this] {
		append(sync_begin);
		append_prompt();
		append(sync_end);

		terminal_.write(out_buf_);
		out_buf_.clear();
	};

	if(lock_console) {
		std::lock_guard guard(console_lock_);
		draw();
	} else {
		draw();
	}
}

void CommandSink::append_prompt() {
	const auto [rows, cols] = terminal_.get_size();
	const auto width = static_cast<std::size_t>(cols);
	const auto prompt_size = config_.prompt.size();
	const auto available = width > prompt_size + 1? width - prompt_size - 1 : 0u; // todo, size_t literal

	// scroll horizontally so that the cursor stays in view
	const auto cursor = std::min<std::size_t>(cursor_pos_, command_.size());
	const auto start = cursor > available? cursor - available : 0u;

	const auto visible_command = std::string_view(command_).substr(start, available);
	const auto visible_suggestion = hint_substring().substr(0, available - visible_command.size());
	const auto cursor_col = std::min(prompt_size + (cursor - start) + 1, width);

	const auto& theme = config_.theme;
	const auto row = std::to_string(rows);

	append("\x1b[?25l"); // hide cursor
	append("\x1b[");
	append(row);
	append(";1H");       // move
	append("\x1b[2K");   // erase line
	append_style(theme.prompt);
	append(config_.prompt);
	append_style(theme.input);
	append(visible_command);
	append_style(theme.suggestion);
	append(visible_suggestion);
	append_style(theme.reset);
	append("\x1b[");
	append(row);
	append(";");
	append(std::to_string(cursor_col));
	append("H");
	append("\x1b[?25h"); // restore cursor
}

void CommandSink::dispatch_command() {
	std::string line;
	
	{
		std::lock_guard guard(console_lock_);
		line = std::exchange(command_, {});
		cursor_pos_ = 0;
		hint_.clear();
	}

	redraw_prompt(true);
	boost::trim(line);

	if(line.empty()) {
		return;
	}

	if(!invoke(line)) {
		constexpr std::string_view message =
			"Unable to execute command, no command handler has been registered\n";

		std::lock_guard guard(console_lock_);

		if(config_.colours) {
			terminal_.write(config_.theme.text.conerr);
		}

		write_buffer(message, false);

		if(config_.colours) {
			terminal_.write(config_.theme.reset);
		}

		redraw_prompt(false);
	}

	if(cmd_history_store_) {
		const auto res = cmd_history_store_->insert(std::move(line));

		if(res != CommandHistoryStore::Result::success) {
			const auto msg = std::format(
				"Internal command sink error: insert error, {}", to_string(res)
			);

			std::lock_guard guard(console_lock_);
			write_buffer(msg, true);
		}
	} else {
		cmd_history_.insert(std::move(line));
	}
}

void CommandSink::history_scroll(detail::CommandHistory::ScrollDirection dir) {
	const auto line = cmd_history_.scroll(dir, command_);

	if(!line) {
		return;
	}

	{
		std::lock_guard guard(console_lock_);
		command_ = *line;
		cursor_pos_ = command_.size();
	}

	update_completion_hint();
	redraw_prompt(false);
}

void CommandSink::delete_character(bool after, const KeyEvent& event) {
	{
		std::lock_guard guard(console_lock_);

		if(after) {
			if(cursor_pos_ < command_.size()) {
				command_.erase(cursor_pos_, 1);
			}
		} else if(cursor_pos_ > 0) {
			if(has_modifier(event.modifier, KeyModifier::alt)) {
				const auto pos = command_.find_last_of(' ', cursor_pos_ - 1);

				if(pos != std::string::npos) {
					command_.erase(pos, cursor_pos_ - pos);
					cursor_pos_ = pos;
				} else {
					command_.erase(0, cursor_pos_);
					cursor_pos_ = 0;
				}
			} else {
				command_.erase(--cursor_pos_, 1);
			}
		}
	}

	update_completion_hint();
	redraw_prompt(true);
}

void CommandSink::buffer_scroll(CursorDirection dir, const KeyEvent& event) {
	std::lock_guard guard(console_lock_);

	if(has_modifier(event.modifier, KeyModifier::alt)) {
		if(dir == CursorDirection::back && cursor_pos_) {
			auto pos = command_.find_last_not_of(' ', cursor_pos_ - 1);

			if(pos != std::string::npos) {
				pos = command_.find_last_of(' ', pos);
			}

			cursor_pos_ = pos == std::string::npos? 0 : pos + 1;
		} else if(dir == CursorDirection::forward && cursor_pos_ < command_.size()) {
			auto pos = command_.find_first_not_of(' ', cursor_pos_);

			if(pos != std::string::npos) {
				pos = command_.find_first_of(' ', pos);
			}

			cursor_pos_ = pos == std::string::npos? command_.size() : pos;
		}

	} else {
		if(dir == CursorDirection::back) {
			if(cursor_pos_ > 0) {
				--cursor_pos_;
			}
		} else if(cursor_pos_ < command_.size()) {
			++cursor_pos_;
		}
	}

	redraw_prompt(false);
}

void CommandSink::insert_character(char ch) {
	if(command_.size() >= max_command_length) {
		return;
	}

	{
		std::lock_guard guard(console_lock_);
		command_.insert(cursor_pos_, 1, ch);
		++cursor_pos_;
	}

	const auto suggestion = hint_substring();

	// prevent calling the handler for every key stroke if we
	// know the result wouldn't change
	if((suggestion.empty() && !hint_.empty()) ||
		command_.size() == 1 ||
		cursor_pos_ != command_.size()) {
		update_completion_hint();
	}

	redraw_prompt(true);
}

void CommandSink::read_console_input(std::stop_token token) {
	while(!token.stop_requested()) {
		const auto event = terminal_.read_key();

		if(token.stop_requested()) {
			break;
		}

		switch(event.key) {
			case Key::character:
				if(std::isprint(static_cast<unsigned char>(event.ch))) {
					insert_character(static_cast<char>(event.ch));
				}
				break;
			case Key::enter:
				dispatch_command();
				break;
			case Key::tab:
				autocomplete();
				break;
			case Key::backspace:
				delete_character(false, event);
				break;
			case Key::del:
				delete_character(true, event);
				break;
			case Key::up:
				history_scroll(detail::CommandHistory::ScrollDirection::up);
				break;
			case Key::down:
				history_scroll(detail::CommandHistory::ScrollDirection::down);
				break;
			case Key::left:
				buffer_scroll(CursorDirection::back, event);
				break;
			case Key::right:
				buffer_scroll(CursorDirection::forward, event);
				break;
			case Key::home:
				cursor_reposition(CursorPosition::start);
				break;
			case Key::end:
				cursor_reposition(CursorPosition::end);
				break;
			case Key::interrupted:
				break;
			case Key::escape:
				[[fallthrough]];
			case Key::other:
				break;
			case Key::end_of_input:
				return;
		}
	}
}

void CommandSink::autocomplete() {
	AutocompleteFn handler;

	{
		std::lock_guard guard(callback_lock_);

		if(!autocomplete_fn_) {
			return;
		}

		handler = autocomplete_fn_;
	}

	const auto result = handler(command_);

	if(result.records.empty()) {
		return;
	}

	{
		std::lock_guard guard(console_lock_);
		command_ = result.substring;
		cursor_pos_ = command_.size();
	}

	print_command_table(result.records);
	update_completion_hint();
	redraw_prompt(true);
}

void CommandSink::print_command_table(std::span<const commands::Suggestions::Record> matches) {
	boost::container::small_vector<char, max_table_buf_size> buffer;
	const auto [_, cols] = terminal_.get_size();
	generate_command_table(matches, buffer, cols);

	std::lock_guard guard(console_lock_);
	write_buffer(buffer, false);
}

void CommandSink::cursor_reposition(CursorPosition position) {
	std::lock_guard guard(console_lock_);
	cursor_pos_ = position == CursorPosition::start? 0 : command_.size();
	redraw_prompt(false);
}

void CommandSink::clear_console() {
	std::lock_guard guard(console_lock_);

	terminal_.clear_screen();
	log_line_used_ = false;

	const auto [rows, _] = terminal_.get_size();
	terminal_.set_log_region(rows);

	redraw_prompt(false);
}

void CommandSink::update_completion_hint() {
	std::string suggested;

	{
		std::lock_guard guard(callback_lock_);

		if(!completion_hint_fn_) {
			return;
		}

		suggested = completion_hint_fn_(command_);
	}

	std::lock_guard guard(console_lock_);
	hint_ = std::move(suggested);
}

void CommandSink::register_autocomplete(AutocompleteFn handler) {
	std::lock_guard guard(callback_lock_);
	autocomplete_fn_ = std::move(handler);
}

void CommandSink::register_handler(CommandFn handler) {
	std::lock_guard guard(callback_lock_);
	handler_fn_ = std::move(handler);
}

void CommandSink::register_completion_hint(CompletionHintFn handler) {
	std::lock_guard guard(callback_lock_);
	completion_hint_fn_ = std::move(handler);
}

bool CommandSink::invoke(const std::string_view command) {
	std::lock_guard lock(callback_lock_);

	if(!handler_fn_) {
		return false;
	}

	handler_fn_(command);
	return true;
}

void CommandSink::set_theme(Theme theme) {
	std::lock_guard guard(console_lock_);
	config_.theme = std::move(theme);
	apply_theme();
	redraw_prompt(false);
}

void CommandSink::apply_theme() {
	if(!config_.colours) {
		return;
	}

	terminal_.write(config_.theme.cursor);

	if(!config_.no_background) {
		terminal_.write(config_.theme.bg);
	}
}

void CommandSink::reset_theme() {
	terminal_.write(ansi_reset);
	terminal_.write(cursor_reset);
}

void CommandSink::write_buffer(std::span<const char> buffer, bool redraw) {
	if(!buffer.empty()) {
		const auto [rows, _] = terminal_.get_size();
		terminal_.set_log_region(static_cast<int>(rows));

		// scroll the log region up
		if(log_line_used_) {
			terminal_.write("\x1b[S");
		}

		terminal_.move_to(std::max(1u, rows - 1), 1);
		terminal_.clear_line();

		auto text = std::string_view(buffer.data(), buffer.size());

		if(text.ends_with('\n')) {
			text.remove_suffix(1);
		}

		terminal_.write(text);
		log_line_used_ = true;
	}

	// only request a redraw if buffer isn't out_buf_
	if(redraw) {
		redraw_prompt(false);
	}
}

} // posix, log, ember