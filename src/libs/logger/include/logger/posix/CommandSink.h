/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <commands/Suggestions.h>
#include <logger/CommandSink.h>
#include <logger/ConsoleColour.h>
#include <logger/detail/CommandHistory.h>
#include <logger/detail/CommandHistoryStore.h>
#include <logger/posix/CommandSinkOptions.h>
#include <logger/posix/Themes.h>
#include <logger/posix/TerminalControl.h>
#include <boost/container/small_vector.hpp>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <cstddef>

namespace ember::log::posix {

class CommandSink final : public log::CommandSink {
	static constexpr std::string_view sink_name { "PosixCommandSink" };

	enum class CursorDirection {
		back, forward
	};

	enum class CursorPosition {
		start, end
	};

	static constexpr auto sv_reserve = 256u;
	static constexpr auto reserve_buf_size = 512u;
	static constexpr auto timestamp_buf_size = 64u;
	static constexpr auto max_command_length = 256u;
	static constexpr auto max_table_buf_size = 4096u;
	static constexpr auto max_buf_size = 65536u;
	
	CommandSinkOptions config_;

	CommandFn handler_fn_;
	AutocompleteFn autocomplete_fn_;
	CompletionHintFn completion_hint_fn_;

	std::mutex callback_lock_;
	std::mutex console_lock_;

	std::string command_;
	std::string hint_;
	std::jthread input_reader_;
	TerminalControl terminal_;
	bool log_line_used_ = false;
	std::string prefix_pad_;
	std::size_t cursor_pos_ = 0;

	detail::CommandHistory cmd_history_;
	std::unique_ptr<detail::CommandHistoryStore> cmd_history_store_;

	boost::container::small_vector<char, sv_reserve> out_buf_;

	std::string_view hint_substring();

	void print_command_table(std::span<const commands::Suggestions::Record> matches);
	std::string_view generate_timestamp(std::span<char> buffer);

	void redraw_prompt(bool lock_console);
	void append_prompt();
	void append_style(std::string_view style);

	void history_scroll(detail::CommandHistory::ScrollDirection dir);
	void buffer_scroll(CursorDirection dir, const KeyEvent& event);
	void insert_character(char ch);
	void delete_character(bool after, const KeyEvent& event);
	void cursor_reposition(CursorPosition position);
	void update_completion_hint();
	void apply_theme();
	void reset_theme();
	bool should_log(Severity severity, Filter type) const;
	void begin_log();
	void begin_update();
	void end_update();

	void read_console_input(std::stop_token token);
	void dispatch_command();

	void write_buffer(std::span<const char> buffer, std::string_view style = {});
	void buffer_record(Severity severity, std::string_view prefix, std::string_view record, std::string_view timestamp);
	void append(std::string_view fragment);

	void autocomplete();

public:
	explicit CommandSink(CommandSinkOptions options);
	~CommandSink();

	CommandSink(const CommandSink&) = delete;
	CommandSink& operator=(const CommandSink&) = delete;

	void stop();

	void write(Severity severity, Filter type, std::string_view prefix, std::string_view record, bool flush) override;
	void batch_write(std::span<const std::tuple<RecordDetail, std::string_view, std::string>> records) override;

	void set_theme(Theme theme);

	void register_handler(CommandFn handler) override;
	void register_autocomplete(AutocompleteFn handler) override;
	void register_completion_hint(CompletionHintFn handler) override;

	void clear_console() override;
	bool invoke(std::string_view command) override;

	bool unique() const override { return true; }

	static constexpr std::string_view name() { return sink_name; }
};

} // posix, log, ember