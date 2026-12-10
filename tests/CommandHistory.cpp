/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <logger/detail/CommandHistory.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <string_view>
#include <ranges>

using namespace ember;
using namespace ember::log::detail;
using enum CommandHistory::ScrollDirection;

TEST(CommandHistory, Capacity) {
	constexpr auto capacity { 100u };
	CommandHistory history(capacity);
	ASSERT_EQ(capacity, history.capacity());
}

TEST(CommandHistory, SingleInsert) {
	CommandHistory history;
	ASSERT_TRUE(history.empty());
	ASSERT_TRUE(history.insert("test_command"));
	auto command = history.scroll(up);
	ASSERT_EQ(command, "test_command");
	ASSERT_FALSE(history.empty());
}

TEST(CommandHistory, InsertDuplicate) {
	CommandHistory history;
	ASSERT_TRUE(history.insert("test_command"));
	ASSERT_FALSE(history.insert("test_command"));
	ASSERT_EQ(history.size(), 1);
}

TEST(CommandHistory, Scrolling) {
	CommandHistory history;
	history.insert("test_command");
	ASSERT_FALSE(history.scrolling());
	history.scroll(up);
	ASSERT_TRUE(history.scrolling());
}

TEST(CommandHistory, InsertMaxSize) {
	CommandHistory history(5);
	history.insert("1");
	history.insert("2");
	history.insert("3");
	history.insert("4");
	history.insert("5");
	ASSERT_EQ(history.size(), 5);
	history.insert("6");
	ASSERT_EQ(history.size(), 5);
}

TEST(CommandHistory, Current) {
	CommandHistory history;
	ASSERT_TRUE(history.current().empty());
	history.insert("command");
	history.scroll(up);
	ASSERT_TRUE(history.current() == "command");
}

TEST(CommandHistory, ScrollStash) {
	CommandHistory history;
	history.insert("command");
	history.scroll(up, "stashed");
	auto stash = history.scroll(down);
	ASSERT_TRUE(stash);
	ASSERT_EQ(*stash, "stashed");
}

TEST(CommandHistory, Scroll) {
	CommandHistory history(5);

	std::array<std::string, 5> entries {
		"1", "2", "3", "4", "5"
	};

	for(auto& entry : entries) {
		history.insert(entry);
	}

	std::ranges::reverse(entries);

	for(const auto& entry : entries) {
		ASSERT_EQ(*history.scroll(up), entry);
	}
	
	// exceed max history, ensure overwrite
	history.insert("6");
	ASSERT_EQ(*history.scroll(up), "6");
}

TEST(CommandHistory, ScrollDownEmpty) {
	CommandHistory history;
	ASSERT_FALSE(history.scroll(down));
}

TEST(CommandHistory, ScrollingReset) {
	CommandHistory history;
	history.insert("command");
	history.scroll(up);
	ASSERT_TRUE(history.scrolling());
	history.scroll(down);
	ASSERT_FALSE(history.scrolling());
}

TEST(CommandHistory, Iteration) {
	std::array<std::string, 5> entries {
		"1", "2", "3", "4", "5"
	};

	CommandHistory history;

	for(auto& entry : entries) {
		history.insert(entry);
	}

	for(const auto [entry, expected] : std::views::zip(history, entries)) {
		ASSERT_EQ(entry, expected);
	}
}

TEST(CommandHistory, Empty) {
	CommandHistory history;
	ASSERT_TRUE(history.empty());
	history.insert("foo");
	ASSERT_FALSE(history.empty());
}