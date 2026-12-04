/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <commands/Suggestions.h>
#include <logger/detail/StreamBuffer.h>
#include <shared/utility/Truncate.h>
#include <bprinter/table_printer.h>
#include <algorithm>
#include <ostream>
#include <span>

namespace ember::log {

using namespace detail;

template<typename Buffer>
static void CommandSink::generate_command_table(std::span<const commands::Suggestions::Record> matches,
                                                Buffer& buffer,
                                                unsigned int cols) {
	StreamBuffer stream_buffer(buffer);
	std::ostream stream(&stream_buffer);

	const auto columns = std::max(std::min(
		static_cast<unsigned int>(cols), table_max_cols
	) - table_padding, table_min_cols - table_padding);

	const auto table_name_cols = std::max(columns / 3, table_name_min_cols);
	const auto table_desc_cols = std::max(columns - table_name_cols, table_desc_min_cols);

	bprinter::TablePrinter printer(&stream);
	printer.AddColumn("Command", table_name_cols);
	printer.AddColumn("Description", table_desc_cols);
	printer.PrintHeader();

	for(const auto& match : matches) {
		utility::write_pretty_truncate(printer, match.name, table_name_cols);
		utility::write_pretty_truncate(printer, match.desc, table_desc_cols);
	}

	printer.PrintFooter();
}

} // log, ember