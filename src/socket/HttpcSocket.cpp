/* HttpcSocket.cpp

   Copyright (C) 2014 - 2026 Marc Postema (mpostema09 -at- gmail.com)

   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License
   as published by the Free Software Foundation; either version 2
   of the License, or (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
   Or, point your browser to http://www.gnu.org/copyleft/gpl.html
*/
#include <socket/HttpcSocket.h>

#include <Log.h>
#include <socket/SocketClient.h>
#include <StringConverter.h>

#include <chrono>
#include <cctype>
#include <thread>

#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>

	namespace {
		const int HTTPC_TIMEOUT = 4;

		/// A message (headers and content) that is bigger is not accepted. The biggest that we
		/// expect is the XML with the settings.
		constexpr std::size_t HTTPC_MAX_MESSAGE_SIZE = 1024 * 1024;

		/// The whole message has to be received within this time. Without this a client that
		/// sends a byte now and then keeps this (only) thread busy for ever.
		constexpr std::chrono::seconds HTTPC_MAX_RECEIVE_TIME(15);
	}

	// =========================================================================
	//  -- Constructors and destructor -----------------------------------------
	// =========================================================================
	HttpcSocket::HttpcSocket() {}

	// =========================================================================
	//  -- Other member functions ----------------------------------------------
	// =========================================================================

	ssize_t HttpcSocket::recvHttpcMessage(SocketClient &client, int recv_flags) {
		return recv_recvfrom_httpc_message(client, recv_flags, nullptr, nullptr);
	}

	ssize_t HttpcSocket::recvfromHttpcMessage(SocketClient &client, int recv_flags,
		struct sockaddr_in *si_other, socklen_t *addrlen) {
		return recv_recvfrom_httpc_message(client, recv_flags, si_other, addrlen);
	}

	ssize_t HttpcSocket::recv_recvfrom_httpc_message(SocketClient &client,
		int recv_flags, struct sockaddr_in *si_other, socklen_t *addrlen) {
		std::size_t read_len = 0;
		std::size_t timeout = HTTPC_TIMEOUT;
		bool done = false;
		bool end = false;
		std::size_t actualSize = 0;

		client.clearMessage();

		const auto deadline = std::chrono::steady_clock::now() + HTTPC_MAX_RECEIVE_TIME;

		// read until we have '\r\n\r\n' (end of HTTP/RTSP message) then check
		// if the header field 'Content-Length' is present
		do {
			// Too slow or too big, this is not a request that we want to handle. Returning -1
			// makes that the connection is closed.
			if (std::chrono::steady_clock::now() > deadline || read_len > HTTPC_MAX_MESSAGE_SIZE) {
				return -1;
			}
			char buf[1024];
			const ssize_t size = ::recvfrom(client.getFD(), buf, sizeof(buf)-1, recv_flags, (struct sockaddr *)si_other, addrlen);
			if (size > 0) {
				read_len += size;
				// terminate
				buf[size] = 0;
				client.addMessage(buf);
				// reset timeout again
				timeout = HTTPC_TIMEOUT;
				// end of message "\r\n\r\n" ?
				if (!end) {
					const std::string::size_type headerSize = client.getRawMessage().find("\r\n\r\n");
					end = headerSize != std::string::npos;

					// check do we need to read more?
					const std::string parameter = client.getHeaders().getFieldParameter("Content-Length");
					std::size_t contentLength = 0;
					if (!parameter.empty()) {
						// A value that is not a (usable) number is not accepted
						if (!std::isdigit(static_cast<unsigned char>(parameter[0]))) {
							return -1;
						}
						try {
							contentLength = std::stoul(parameter);
						} catch (...) {
							return -1;
						}
						if (contentLength > HTTPC_MAX_MESSAGE_SIZE) {
							return -1;
						}
					}
					if (contentLength > 0) {
						// now check did we read it all
						actualSize = headerSize + contentLength + 4; // 4 = "\r\n\r\n"
						done = actualSize == client.getRawMessage().size();
					} else if (end) {
						done = true;
					}
				} else {
					// now check did we read it all this time around?
					done = actualSize == client.getRawMessage().size();
				}
			} else {
				if (timeout != 0 && size == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
					std::this_thread::sleep_for(std::chrono::milliseconds(500));
					--timeout;
				} else {
					return size;
				}
			}
		} while (!done);

		return read_len;
	}
