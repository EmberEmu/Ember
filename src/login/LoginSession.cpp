/*
 * Copyright (c) 2015 - 2026 Ember
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "LoginSession.h"
#include "LoginHandlerBuilder.h"
#include "FilterTypes.h"
#include <logger/Logger.h>
#include <shared/metrics/Metrics.h>
#include <boost/asio/post.hpp>
#include <exception>
#include <functional>
#include <memory>
#include <utility>

namespace ember {

LoginSession::LoginSession(SessionManager& sessions,
                           tcp::StrandSocket socket,
                           log::Logger& logger,
                           thread::ThreadPool& pool,
                           const LoginHandlerBuilder& builder)
		: NetworkSession(sessions, std::move(socket), logger)
		, handler_(builder.create(remote_address()))
		, logger_(logger)
		, pool_(pool)
		, grunt_handler_(logger) {
	handler_.send = [&](auto& packet) {
		write_packet(packet, nullptr);
	};

	handler_.send_notify = [&](auto& packet, auto cb) mutable {
		write_packet(packet, std::move(cb));
	};

	handler_.execute = [&](auto action) {
		execute(std::move(action));
	};
}

bool LoginSession::handle_packet(BufferType& buffer) {
	LOG_TRACE(logger_, log_func);

	auto result = grunt_handler_.process_buffer(buffer);

	if(!result) {
		LOG_TRACE(logger_, "process_buffer error ({}): {}",
			remote_address(), std::to_underlying(result.error()));
		return false;
	}
	
	const grunt::Packet* packet = *result;

	if(packet) {
		LOG_TRACE(logger_, "{} -> {}", remote_address(), grunt::to_string(packet->opcode));
		auto result = handler_.update_state(*packet);
		return result == LoginHandler::Result::success;
	}

	return true;
}

void LoginSession::execute(std::unique_ptr<Action> action) {
	LOG_TRACE(logger_, log_func);

	auto self(shared_from_this());

	pool_.run([&, action = std::move(action), self]() mutable {
		action->execute();

		boost::asio::post(get_executor(), [&, action = std::move(action), self] {
			if(!is_stopped()) {
				completion(*action.get());
			}
		});
	});
}

void LoginSession::completion(Action& action) try {
	LOG_TRACE(logger_, log_func);

	if(handler_.update_state(action) != LoginHandler::Result::success) {
		close_session();
	}
} catch(const std::exception& e) {
	LOG_DEBUG(logger_, e.what());
	close_session();
}

void LoginSession::write_packet(const grunt::Packet& packet, WriteCallback&& cb) {
	LOG_TRACE(logger_, log_func);
	LOG_TRACE(logger_, "{} <- {}", remote_address(), grunt::to_string(packet.opcode));
	write(packet, std::move(cb));
}

} // ember