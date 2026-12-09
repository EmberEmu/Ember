/*
 * Copyright (c) 2016 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include "Types.h"
#include <logger/LoggerFwd.h>
#include <string>

namespace ember::dbc {

void generate_dbc_template(const types::Struct* dbc, const std::string& out_path, log::Logger& logger);

} // dbc, ember