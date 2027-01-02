/*
 * Copyright (c) 2026 - 2027 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "CommandHelpers.h"
#include <banner/Version.h>
#include <commands/Utility.h>
#include <logger/posix/CommandSink.h>
#include <logger/Logger.h>
#include <shared/utility/Truncate.h>
#include <bprinter/table_printer.h>
#include <algorithm>
#include <ranges>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <cassert>

namespace ember::utility {

std::string reassemble_command(std::span<const std::string> tokens, std::size_t depth) {
	return tokens
		| std::views::take(depth)
		| std::views::join_with(' ')
		| std::ranges::to<std::string>();
}

void handle_help_command(const commands::Arguments& arguments, const commands::Command& root, log::Logger& logger) {
	if(arguments.empty()) {
		LOG_CONSOLE(
			logger,
			R"(Type help "<command>" (quoted) to display command usage or press tab for autocompletion)"
		);

		return;
	}

	const auto command = arguments["command"].as<std::string>();
	const auto tokens = commands::parse_input(command);
	const auto result = root.find(tokens);

	if(result.command) {
		const auto command_no_args = reassemble_command(tokens, result.depth);
		LOG_CONSOLE(logger, "Usage: {} {}", command_no_args, result.command->usage_string());
		LOG_CONSOLE(logger, "Description: {}", result.command->description());
	} else {
		LOG_CONERR(logger, R"(Command "{}" not found)", command);
	}
}

void print_themes(std::span<const log::posix::ThemeView> themes,
                  std::span<const std::string> files,
                  log::Logger& logger) {
	constexpr std::size_t min_name_len = 20u; // todo, size_t literals on bump
	constexpr std::size_t max_desc_len = 80u;
	constexpr std::size_t min_desc_len = 10u;

	auto name_len = min_name_len;

	for(const auto& theme : themes) {
		name_len = std::max(name_len, theme.name.size());
	}

	for(const auto& file : files) {
		name_len = std::max(name_len, file.size());
	}

	const auto extra = name_len - min_name_len;
	const auto desc_len = max_desc_len - std::min(extra, max_desc_len - min_desc_len);

	std::stringstream stream;
	stream << "Available themes:" << '\n';

	bprinter::TablePrinter printer(&stream);

	printer.AddColumn("Name", name_len);
	printer.AddColumn("Description", desc_len);
	printer.PrintHeader();

	for(const auto& theme : themes) {
		utility::write_pretty_truncate(printer, theme.name, name_len);
		utility::write_pretty_truncate(printer, theme.desc, desc_len);
	}

	for(const auto& file : files) {
		utility::write_pretty_truncate(printer, file, name_len);
		utility::write_pretty_truncate(printer, "Custom theme file", desc_len);
	}

	printer.PrintFooter();
	LOG_CONSOLE(logger, stream.view());
}

std::vector<std::string> theme_file_list_relative(const std::filesystem::path& path) {
	std::vector<std::string> files;

	if(std::filesystem::is_directory(path)) {
		for(auto& file : std::filesystem::directory_iterator(path)) {
			if(file.path().string().ends_with(".theme.json")) {
				files.emplace_back(file.path().filename().string());
			}
		}
	}

	return files;
}

void handle_theme_list_command(const std::filesystem::path& path, log::Logger& logger) {
	const auto themes = log::posix::builtin_themes();
	const auto files = theme_file_list_relative(path);

	if(themes.empty() && files.empty()) {
		LOG_CONSOLE(logger, "No themes available");
	} else {
		print_themes(themes, files, logger);
	}
}

commands::Suggestions handle_theme_set_autocomplete(std::span<const std::string> tokens,
                                                    const std::filesystem::path& path) {
	if(tokens.size() > 1) {
		return {};
	}

	commands::Suggestions results;
	const auto prefix = tokens.empty()? std::string_view{} : tokens.front();

	const auto add = [&](std::string_view name, std::string_view desc) {
		if(name.starts_with(prefix)) {
			results.records.emplace_back(std::string(name), std::string(desc));
		}
	};

	for(const auto& theme : log::posix::builtin_themes()) {
		add(theme.name, theme.desc);
	}

	for(const auto& file : theme_file_list_relative(path)) {
		add(file, "Custom theme file");
	}

	// todo, move out of impl or another approach?
	results.substring = commands::impl::longest_prefix(results.records);
	return results;
}

void handle_theme_set_command(const commands::Arguments& arguments,
                              const std::filesystem::path& path,
                              log::Logger& logger) try {
	const auto sink = logger.fetch_sink(log::posix::CommandSink::name());

	if(!sink) {
		throw std::runtime_error("themes are only supported by the POSIX output sink");
	}
	
	auto posix_sink = std::dynamic_pointer_cast<log::posix::CommandSink>(sink);

	if(!posix_sink) {
		throw std::runtime_error("unable to cast output sink to POSIX sink");
	}

	const auto name = arguments["name"].as<std::string>();

	auto theme = log::posix::has_builtin_theme(name)
		? log::posix::builtin_theme(name)
		: log::posix::load_theme(path / name);

	const std::string theme_name(theme.name);

	posix_sink->set_theme(std::move(theme));
	posix_sink->clear_console();

	LOG_CONSOLE(logger, "Theme set to {}", theme_name);
} catch(const std::exception& e) {
	LOG_CONERR(logger, "Error setting theme: {}", e.what());
}

void handle_cls_command(log::Logger& logger) {
	const auto result = logger.fetch_unique(log::CommandSink::type());

	if(!result) {
		SLOG_ERROR(logger, "Could not locate a command sink, cannot execute cls");
		return;
	}

	auto& sink = static_cast<log::CommandSink&>(*result);
	sink.clear_console();
}

// command handler keeps 'root' alive so shared_ptr & weak_ptr is not strictly necessary
// but it also doesn't hurt since this not performance sensitive
void register_common_commands(std::shared_ptr<commands::Command> root, log::Logger& logger) {
	const std::weak_ptr weak_root(root);

	root->insert("help")
		->description("Display console command usage information")
		->argument<std::string>("command", commands::optional)
		->handler([&logger, weak_root](const auto& arguments) {
			if(auto locked = weak_root.lock()) {
				handle_help_command(arguments, *locked, logger);
			} else {
				LOG_CONERR(logger, "Unable to display help, commands unavailable");
			}
		});

	root->insert("version")
		->description("Display version and build information")
		->handler([&logger](const auto&) {
			LOG_CONSOLE(
				logger, "{}, {} ({}, {})", build::version, build::git_hash, build::date, build::time
			);
		});

	root->insert("cls")
		->description("Clears the console")
		->handler([&logger](const auto&) {
			handle_cls_command(logger);
		});
}

void register_theme_commands(std::shared_ptr<commands::Command> root, log::Logger& logger, std::filesystem::path theme_path) {
	auto theme_cmd = root->insert("theme")
		->description("Console theme options");

	theme_cmd->insert("set")
		->description("Change the console's current theme")
		->argument<std::string>("name")
		->handler([&logger, theme_path](const auto& arguments) {
			handle_theme_set_command(arguments, theme_path, logger);
		})
		->autocomplete([theme_path](const auto& tokens) {
			return handle_theme_set_autocomplete(tokens, theme_path);
		});

	theme_cmd->insert("list")
		->description("Display available console themes")
		->handler([&logger, theme_path](const auto&) {
			handle_theme_list_command(theme_path, logger);
		});
}

} // utility, ember