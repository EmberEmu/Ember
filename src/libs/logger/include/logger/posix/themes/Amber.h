/*
 * Copyright (c) 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <logger/posix/Theme.h>

namespace ember::log::posix::themes {

inline constexpr ThemeView Amber {
	.name = "amber",
	.desc = "Retro orange phosphor, although not actually monochromatic",
	.prefix {
		.trace  = "\033[38;2;130;53;0m",
		.debug  = "\033[38;2;130;53;0m",
		.info   = "\033[38;2;130;53;0m",
		.warn   = "\033[38;2;130;53;0m",
		.error  = "\033[38;2;130;53;0m",
		.fatal  = "\033[38;2;130;53;0m",
		.con    = "\033[38;2;130;53;0m",
		.conerr = "\033[38;2;130;53;0m",
	},
	.tag {
		.trace  = "\033[38;2;217;111;0m",
		.debug  = "\033[38;2;240;128;0m",
		.info   = "\033[38;2;255;149;0m",
		.warn   = "\033[38;2;255;170;50m",
		.error  = "\033[38;2;255;136;0m",
		.fatal  = "\033[1;38;2;255;208;128m",
		.con    = "\033[38;2;255;160;20m",
		.conerr = "\033[38;2;255;145;0m",
	},
	.text {
		.trace  = "\033[38;2;217;111;0m",
		.debug  = "\033[38;2;240;128;0m",
		.info   = "\033[38;2;255;149;0m",
		.warn   = "\033[38;2;255;170;50m",
		.error  = "\033[38;2;255;136;0m",
		.fatal  = "\033[1;38;2;255;208;128m",
		.con    = "\033[38;2;255;160;20m",
		.conerr = "\033[38;2;255;145;0m",
	},
	.prompt     = "\033[38;2;255;170;50m",
	.input      = "\033[38;2;255;190;90m",
	.suggestion = "\033[38;2;190;85;0m",

	.bg        = "\033[48;2;38;16;5m",
	.timestamp = "\033[38;2;190;85;0m",
	.cursor    = "\033]12;#FFAA32\007",
	.reset     = "\033[39;22m"
};

} // themes, log, posix, ember