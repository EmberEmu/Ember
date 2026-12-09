/*
 * Copyright (c) 2021 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "SchemaParser.h"
#include <logger/Logger.h>
#include <logger/ConsoleSink.h>
#include <logger/FileSink.h>
#include <shared/utility/polyfill/print>
#include <boost/program_options.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>

using namespace ember;
namespace opts = boost::program_options;

int launch(const opts::variables_map& args, log::Logger& logger);
void configure_logger(log::Logger& logger, const opts::variables_map& args);
opts::variables_map parse_arguments(int argc, const char* argv[]);

int main(int argc, const char* argv[]) try {
	const auto args = parse_arguments(argc, argv);
	log::Logger logger;
	configure_logger(logger, args);
	return launch(args, logger);
} catch(const std::exception& e) {
	std::println(stderr, "{}", e.what());
	return EXIT_FAILURE;
}

int launch(const opts::variables_map& args, log::Logger& logger) try {
	const auto& out_path = args["out"].as<std::string>();
	const auto& tpl_path = args["tpl"].as<std::string>();
	const auto& schemas = args["schemas"].as<std::vector<std::string>>();

	ember::SchemaParser parser(tpl_path, out_path);

	for(const auto& schema : schemas) {
		LOG_INFO(logger, "Generating service for {}", schema);
		parser.generate(schema);
	}

	return EXIT_SUCCESS;
} catch (const std::exception& e) {
	LOG_FATAL(logger, e.what());
	return EXIT_FAILURE;
}

void configure_logger(log::Logger& logger, const opts::variables_map& args) {
	const auto con_verbosity = args["verbosity"].as<log::Severity>();
	const auto file_verbosity = args["fverbosity"].as<log::Severity>();
	
	auto fsink = std::make_shared<log::FileSink>(
		"file_sink_0", file_verbosity, log::Filter(0), "rpcgen.log", log::FileSink::Mode::append
	);

	log::ConsoleSinkOptions options {
		.name = "console_sink_0",
		.severity = con_verbosity,
		.colours = true,
		.timestamp = false
	};

	auto consink = std::make_shared<log::ConsoleSink>(std::move(options));

	logger->add_sink(std::move(consink));
	logger->add_sink(std::move(fsink));
	log::global_logger(logger);
}

opts::variables_map parse_arguments(const int argc, const char* argv[]) {
	opts::options_description cmdline_opts("Options");
	cmdline_opts.add_options()
		("help,h", "Displays a list of available options")
		("schemas,s", opts::value<std::vector<std::string>>()->multitoken()->required(), ".fbsb schemas")
		("out,o",     opts::value<std::string>()->required(), "Output directory for generated code")
		("tpl,t",     opts::value<std::string>()->default_value("templates/"),
			"Path to the templates")
		("verbosity,v", opts::value<log::Severity>()->default_value(log::Severity::info),
			"Logging verbosity")
		("fverbosity", opts::value<log::Severity>()->default_value(log::Severity::disabled),
			"File logging verbosity");

	opts::variables_map options;
	opts::store(opts::command_line_parser(argc, argv).options(cmdline_opts).run(), options);

	if(options.count("help") || argc <= 1) {
		std::cout << cmdline_opts;
		std::exit(EXIT_SUCCESS);
	}

	opts::notify(options);

	return options;
}