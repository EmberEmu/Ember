/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <commands/Command.h>
#include <commands/Utility.h>
#include <commands/Exception.h>
#include <algorithm>
#include <functional>
#include <ranges>
#include <utility>

namespace ember::commands {

Command::Command(std::string name, _constructor_tag)
	: name_(std::move(name)) {
	if(name_.empty()) {
		throw exception("Command name cannot be empty");
	}
}

std::shared_ptr<Command> Command::create(std::string name) {
	return std::make_shared<Command>(std::move(name), _constructor_tag{});
}

auto Command::validate_arg_count(const std::size_t count) const -> Result {
	if(count < required_arg_count()) {
		return Result::too_few_args;
	} else if(count > args_.size()) {
		return Result::too_many_args;
	}

	return Result::success;
}

ArgMap Command::build_argument_map(std::span<const std::string> values) const {
	ArgMap args;

	for(auto [value, arg] : std::views::zip(values, args_)) {
		auto result = arg.parser->to_any(value);
		args.emplace(arg.name, std::move(result));
	}

	return args;
}

Result Command::execute() {
	return execute({});
}

Result Command::execute_path(std::span<const std::string> tokens, const bool require_match) {
	if(tokens.empty()) {
		return require_match? Result::command_not_found : execute();
	}
	
	// prevent recursive locking in case this is no longer a DAG
	std::shared_ptr<Command> command;
	
	{
		std::lock_guard guard(mutex_);
	
		if(auto it = commands_.find(tokens.front()); it != commands_.end()) {
			command = it->second;
		}
	}
	
	if(require_match && !command) {
		return Result::command_not_found;
	}

	if(command) {
		return command->execute_path(tokens.subspan<1>(), false);
	}
	
	return execute(tokens);
}

Result Command::execute_path(const std::string_view input) {
	const auto tokens = commands::parse_input(input);
	return execute_path(tokens);
}

Result Command::execute_path(std::span<const std::string> tokens) {
	if(tokens.empty()) {
		return Result::empty_input;
	}

	return execute_path(tokens, true);
}

Result Command::execute(std::span<const std::string> arguments) {
	std::shared_ptr<Handler> handler;
	ArgMap args;

	{
		std::lock_guard guard(mutex_);

		if(auto validation = validate_arg_count(arguments.size()); validation != Result::success) {
			return validation;
		}

		args = build_argument_map(arguments);

		if(auto result = can_execute_handler(); result != Result::success) {
			return result;
		}
		
		handler = handler_;
	}

	// handler copy is used to prevent potential deadlocks if a handler invokes its own command
	// recursive mutex would still deadlock if the handler spawned a thread that subsequently called
	// the command again while the handler waited
	(*handler)(std::move(args));
	return Result::success;
}

auto Command::can_execute_handler() const -> Result {
	if(handler_) {
		return Result::success;
	} else {
		return commands_.empty()? Result::unavailable : Result::subcommands;
	}
}

std::shared_ptr<Command> Command::insert_argument(std::string argument,
                                                  std::unique_ptr<ParseArgumentBase> parser,
                                                  const std::type_info& type_info,
                                                  bool required) {
	std::lock_guard guard(mutex_);

	if(required && optional_arg_count() > 0) {
		throw std::invalid_argument(
			"Required arguments must be placed before optional arguments"
		);
	}
		
	args_.emplace_back(
		std::move(argument), required, std::move(parser), type_info
	);

	return this->shared_from_this();
}

std::shared_ptr<Command> Command::description(std::string description) {
	std::lock_guard guard(mutex_);

	description_ = std::move(description);
	return this->shared_from_this();
}

std::shared_ptr<Command> Command::handler(Handler&& handler) {
	std::lock_guard guard(mutex_);

	// shared_ptr to avoid having to copy a potentially heavyweight handler
	// during invocation for thread safety reasons - guaranteeing the lifetime
	// of the handler rather than copying is sufficient
	handler_ = std::make_shared<Handler>(std::move(handler));
	return this->shared_from_this();
}

std::shared_ptr<Command> Command::autocomplete(Autocomplete&& handler) {
	std::lock_guard guard(mutex_);

	autocomplete_ = std::move(handler);
	return this->shared_from_this();
}

std::shared_ptr<Command> Command::flags(const Flags& flags) {
	flags_ = flags;
	return this->shared_from_this();
}

std::vector<Argument> Command::arguments() const {
	std::lock_guard guard(mutex_);
	return args_;
}

const std::string& Command::name() const {
	return name_;
}

const std::string& Command::description() const {
	return description_;
}

std::size_t Command::required_arg_count() const {
	return std::ranges::count_if(args_, 
		[](const auto& arg){ return arg.required; });
}

std::size_t Command::optional_arg_count() const {
	return std::ranges::count_if(args_, 
		[](const auto& arg){ return !arg.required; });
}

CommandsView Command::view() const {
	return CommandsView(commands_, map_mutex_);
}

std::string Command::usage_string() const {
	std::lock_guard guard(mutex_);

	if(args_.empty()) {
		return "<no arguments>";
	}

	std::string result;

	for(const auto& arg : args_) {
		result += (arg.required? "<" : "[") + arg.name + (arg.required ? "> " : "] ");
	}

	return result;
}

std::shared_ptr<Command> Command::insert(std::string name) {
	std::lock_guard guard(map_mutex_);

	auto [entry, _] = commands_.insert_or_assign(
		name, create(name)
	);

	return entry->second;
}

ScopedCommand Command::scoped_insert(std::string name) {
	return scoped_insert(create(std::move(name)));
}

ScopedCommand Command::scoped_insert(std::shared_ptr<Command> command) {
	insert(command);
	return ScopedCommand(std::move(command), this->weak_from_this());
}

void Command::insert(std::shared_ptr<Command> command) {
	std::lock_guard guard(map_mutex_);
	const auto& name = command->name(); // avoid issues if right-to-left evaluation
	commands_.insert_or_assign(name, std::move(command));
}

bool Command::erase_argument(const std::string& argument) {
	std::lock_guard guard(mutex_);

	const auto& remove = std::ranges::remove_if(args_, [&](auto& arg){
		return argument == arg.name;
	});

	args_.erase(remove.begin(), remove.end());
	return !!remove.size();
}

void Command::clear_arguments() {
	std::lock_guard guard(mutex_);
	args_.clear();
}

auto Command::erase(const std::string_view name) -> std::shared_ptr<Command> {
	std::lock_guard guard(map_mutex_);

	auto it = commands_.find(name);

	if(it == commands_.end()) {
		return nullptr;
	}

	return commands_.pull(it).second;
}

bool Command::erase(const std::shared_ptr<const Command>& command) {
	std::lock_guard guard(map_mutex_);

	if(auto it = commands_.find(command->name()); it != commands_.end()) {
		if(it->second == command) {
			commands_.erase(it);
			return true;
		}
	}
	
	return false;
}

void Command::clear_commands() {
	std::lock_guard guard(map_mutex_);
	commands_.clear();
}

std::size_t Command::argument_count() const {
	std::lock_guard guard(mutex_);
	return args_.size();
}

const Flags& Command::flags() const {
	std::lock_guard guard(mutex_);
	return flags_;
}

Suggestions Command::autocomplete(const std::string_view query) const {
	auto tokens = parse_input(query, false);
	auto results = impl::autocomplete_recurse(view(), tokens);

	std::ranges::sort(results.records, [&](const auto& a, const auto& b) {
		return a.name < b.name;
	});
	
	return results;
}

std::optional<Suggestions> Command::autocomplete(const std::span<const std::string> tokens) const {
	std::lock_guard guard(mutex_);

	if(!autocomplete_) {
		return std::nullopt;
	}

	auto suggestions = autocomplete_(tokens);
	suggestions.prefix = impl::longest_prefix(suggestions.records);
	return suggestions;
}

bool Command::has_autocomplete() const {
	std::lock_guard guard(mutex_);
	return !!autocomplete_;
}

SearchResult Command::find(const std::string_view query) const {
	const auto tokens = parse_input(query);
	return find(tokens);
}

SearchResult Command::find(std::span<const std::string> tokens) const {
	// we need go as deep as possible into the subcommand chain
	SearchResult search;
	auto registry = view();

	for(auto& token : tokens) {
		const auto& command_name = token;
		const auto result = registry->find(command_name);

		if(result != registry->end()) {
			++search.depth;
			search.command = result->second;
			registry = search.command->view();
		} else {
			break;
		}
	}

	return search;
}

} // commands, ember