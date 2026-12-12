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

inline constexpr ThemeView Verdant {
	.name = "verdant",
	.desc = "Retro green phosphor, although not actually monochromatic",
	.prefix {
		.trace  = "\033[38;2;15;100;35m",
		.debug  = "\033[38;2;15;100;35m",
		.info   = "\033[38;2;15;100;35m",
		.warn   = "\033[38;2;15;100;35m",
		.error  = "\033[38;2;15;100;35m",
		.fatal  = "\033[38;2;15;100;35m",
		.con    = "\033[38;2;15;100;35m",
		.conerr = "\033[38;2;15;100;35m",
	},
	.tag {
		.trace  = "\033[38;2;32;201;74m",
		.debug  = "\033[38;2;48;232;90m",
		.info   = "\033[38;2;66;255;104m",
		.warn   = "\033[38;2;139;255;117m",
		.error  = "\033[38;2;53;244;90m",
		.fatal  = "\033[1;38;2;197;255;154m",
		.con    = "\033[38;2;92;255;112m",
		.conerr = "\033[38;2;70;255;95m",
	},
	.text {
		.trace  = "\033[38;2;35;210;78m",
		.debug  = "\033[38;2;49;235;88m",
		.info   = "\033[38;2;66;255;104m",
		.warn   = "\033[38;2;143;255;120m",
		.error  = "\033[38;2;58;245;89m",
		.fatal  = "\033[1;38;2;202;255;164m",
		.con    = "\033[38;2;100;255;118m",
		.conerr = "\033[38;2;83;255;103m",
	},
	.prompt     = "\033[38;2;85;255;112m",
	.input      = "\033[38;2;174;255;159m",
	.suggestion = "\033[38;2;30;160;60m",

	.bg        = "\033[48;2;6;26;11m",
	.timestamp = "\033[38;2;30;160;60m",
	.cursor    = "\033]12;#55FF70\007",
	.reset     = "\033[39;22m"
};

} // themes, log, posix, ember