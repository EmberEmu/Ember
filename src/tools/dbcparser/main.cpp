/*
 * Copyright (c) 2014 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "Parser.h"
#include "Generator.h"
#include "DBCGenerator.h"
#include "SQLDDLGenerator.h"
#include "SQLDMLGenerator.h"
#include "Validator.h"
#include <bprinter/table_printer.h>
#include <logger/Logger.h>
#include <logger/ConsoleSink.h>
#include <logger/FileSink.h>
#include <shared/utility/polyfill/print>
#include <boost/program_options.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <stdexcept>
#include <unordered_map>
#include <cstdio>
#include <cstdlib>

using namespace ember;
namespace opts = boost::program_options;
namespace fs = std::filesystem;

int launch(const opts::variables_map& args, log::Logger& logger);
opts::variables_map parse_arguments(int argc, const char* argv[]);
std::vector<std::string> fetch_definitions(std::span<const std::string> paths);
void print_dbc_table(const dbc::types::Definitions& defs);
void print_dbc_fields(const dbc::types::Definitions& defs);
void handle_options(const opts::variables_map& args, const dbc::types::Definitions& defs, log::Logger& logger);
void configure_logger(log::Logger& logger, const opts::variables_map& args);
std::vector<std::string> load_documents(std::span<const std::string> paths);
dbc::types::Definitions run_parser(std::span<std::string> buffers, log::Logger& logger);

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
	const auto def_paths = args["definitions"].as<std::vector<std::string>>();
	const std::vector<std::string> paths = fetch_definitions(def_paths);
	std::vector<std::string> buffers = load_documents(paths);
	const dbc::types::Definitions definitions = run_parser(buffers, logger);
	handle_options(args, definitions, logger);
	return EXIT_SUCCESS;
} catch(const std::exception& e) {
	SLOG_FATAL(logger, e.what());
	return EXIT_FAILURE;
}

dbc::types::Definitions run_parser(std::span<std::string> buffers, log::Logger& logger) {
	dbc::types::Definitions definitions;
	dbc::Parser parser(logger);

	for(auto& buffer : buffers) {
		auto definition = parser.parse(buffer);

		definitions.insert(definitions.end(),
			std::make_move_iterator(definition.begin()),
			std::make_move_iterator(definition.end())
		);
	}

	return definitions;
}

std::vector<std::string> load_documents(std::span<const std::string> paths) {
	std::vector<std::string> buffers;

	for(auto& path : paths) {
		std::string buffer;
		std::ifstream file(path, std::ios::in | std::ios::binary);

		if(!file) {
			throw std::runtime_error(std::format("Unable to open {}", path));
		}

		const auto size = std::filesystem::file_size(path);
		buffer.resize_and_overwrite(size, [&](char* strbuf, std::size_t size) {
			if(!file.read(strbuf, size)) {
				throw std::runtime_error(std::format("Unable to read, {}", path));
			}

			return size;
		});

		buffers.emplace_back(std::move(buffer));
	}

	return buffers;
}

void configure_logger(log::Logger& logger, const opts::variables_map& args) {
	const auto con_verbosity = args["verbosity"].as<log::Severity>();
	const auto file_verbosity = args["fverbosity"].as<log::Severity>();

	auto fsink = std::make_shared<log::FileSink>(
		"file_sink_0", file_verbosity, log::Filter(0), "dbcparser.log", log::FileSink::Mode::append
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

void handle_options(const opts::variables_map& args, const dbc::types::Definitions& defs, log::Logger& logger) {
	dbc::Validator validator(logger);
	auto opts = dbc::Validator::val_skip_foreign_keys;

	// if we're doing code generation for a DBC that references other DBCs, we
	// need to make sure that those references are also valid, otherwise we
	// might generate code that doesn't compile
	if(args["disk"].as<bool>()) {
		opts = static_cast<dbc::Validator::Options>(opts & ~dbc::Validator::val_skip_foreign_keys);
	}

	validator.validate(defs, opts);

	if(args["print-dbcs"].as<bool>()) {
		print_dbc_table(defs);
		return;
	}

	if(args["print-fields"].as<bool>()) {
		print_dbc_fields(defs);
		return;
	}

	const auto& out = args["output"].as<std::string>();

	if(args["dbc-gen"].as<bool>()) {
		for(const auto& dbc : defs) {
			if(dbc->type == dbc::types::Type::t_struct) {
				dbc::generate_dbc_template(static_cast<const dbc::types::Struct*>(dbc.get()), out, logger);
			}
		}
	}

	if(args["disk"].as<bool>()) {
		dbc::generate_common(defs, out, args["templates"].as<std::string>(), logger);
		dbc::generate_disk_source(defs, out, args["templates"].as<std::string>(), logger);
	}

	if(args["sql-schema"].as<bool>()) {
		dbc::generate_sql_ddl(defs, out, logger);
	}

	if(args["sql-data"].as<bool>()) {
		dbc::generate_sql_dml(defs, out, logger);
	}

	LOG_DEBUG(logger, "Done!");
}

void print_dbc_table(const dbc::types::Definitions& defs) {
	const auto comment_len = 45;
	const auto name_len = 26;

	bprinter::TablePrinter printer(&std::cout);
	printer.AddColumn("DBC Name", name_len);
	printer.AddColumn("#", 4);
	printer.AddColumn("Comment", comment_len);
	printer.PrintHeader();

	for(const auto& def : defs) {
		if(def->type == dbc::types::Type::t_struct) {
			const auto dbc = static_cast<const dbc::types::Struct*>(def.get());
			printer << std::string_view(dbc->name).substr(0, name_len) << dbc->fields.size()
				<< dbc->comment;
		}
	}

	printer.PrintFooter();
}

void print_dbc_fields(const dbc::types::Definitions& groups) {
	for(const auto& def : groups) {
		std::cout << def->name << "\n";

		bprinter::TablePrinter printer(&std::cout);
		printer.AddColumn("Field", 32);
		printer.AddColumn("Type", 18);
		printer.AddColumn("Key", 4);
		printer.AddColumn("Comment", 20);
		printer.PrintHeader();

		if(def->type != dbc::types::Type::t_struct) {
			continue;
		}

		const auto dbc = static_cast<const dbc::types::Struct*>(def.get());

		for(const auto& f : dbc->fields) {
			std::string key;

			switch(f.keys.size()) {
				case 1:
					key = f.keys[0].type.data()[0];
					break;
				case 2:
					key = "pf";
					break;
			}

			printer << f.name << f.underlying_type << key << f.comment;
		}

		printer.PrintFooter();
	}
}

std::vector<std::string> fetch_definitions(std::span<const std::string> paths) {
	std::vector<std::string> xml_paths;

	for(const std::filesystem::path& path : paths) {
		if(std::filesystem::is_directory(path)) {
			for(auto& file : fs::directory_iterator(path)) {
				if(file.path().extension() == ".xml") {
					xml_paths.emplace_back(file.path().string());
				}
			}
		} else if(std::filesystem::is_regular_file(path) && path.extension() == ".xml") {
			xml_paths.emplace_back(path.string());
		} else {
			throw std::invalid_argument("Invalid directory or DBC path provided, " + path.string());
		}
	}

	return xml_paths;
}

opts::variables_map parse_arguments(const int argc, const char* argv[]) {
	opts::options_description opt("Options");
	opt.add_options()
		("help,h", "Displays a list of available options")
		("definitions,d", opts::value<std::vector<std::string>>()->multitoken()->default_value({"/"}, "/"),
			"Path to a directory containing DBC definitions or a specific DBC definition. "
			"Multiple paths may be specified but there should be no overlap of DBC definitions.")
		("output,o", opts::value<std::string>()->default_value(""),
			"Directory to save output to")
		("templates,t", opts::value<std::string>()->default_value("templates/"),
			"Path to the code generation templates")
		("verbosity,v", opts::value<log::Severity>()->default_value(log::Severity::info),
			"Logging verbosity")
		("fverbosity", opts::value<log::Severity>()->default_value(log::Severity::disabled),
			"File logging verbosity")
		("disk", opts::bool_switch(),
			"Generate files required for loading DBC data from disk")
		("print-dbcs", opts::bool_switch(),
			"Print out a summary of the DBC definitions in a table")
		("print-fields", opts::bool_switch(),
			"Print out of a summary of the loaded DBC definitions")
		("dbc-gen", opts::bool_switch(),
			"Generate empty DBC files for editing in other tools")
		("sql-schema", opts::bool_switch(),
			"Generate SQL DDL from DBC schemas")
		("sql-data", opts::bool_switch(),
			"Generate SQL DML from DBC files");

	opts::variables_map options;
	opts::store(opts::command_line_parser(argc, argv).options(opt)
	          .style(opts::command_line_style::default_style & ~opts::command_line_style::allow_guessing)
	          .run(), options);

	if(options.count("help") || argc <= 1) {
		std::cout << opt;
		std::exit(EXIT_SUCCESS);
	}

	opts::notify(options);

	return options;
}