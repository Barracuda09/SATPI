/* SocketAttr.cpp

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
#include <socket/SocketAttr.h>

#include <Utils.h>
#include <StringConverter.h>
#include <socket/SocketClient.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <poll.h>
#include <sys/uio.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include <fcntl.h>

	// ===================================================================
	//  -- Constructors and destructor -----------------------------------
	// ===================================================================
	SocketAttr::SocketAttr() :
		_fd(-1),
		_ipAddr("0.0.0.0"),
		_ttl(0) {
		std::memset(&_addr, 0, sizeof(_addr));
	}

	SocketAttr::~SocketAttr() {
		if (_fd != -1) {
			SI_LOG_DEBUG("** Close Connection from @#1:@#2 with fd: @#3",
					_ipAddr, getSocketPort(), _fd);
			CLOSE_FD(_fd);
		}
	}

	// ===================================================================
	//  -- Other member functions ----------------------------------------
	// ===================================================================

	void SocketAttr::closeFD() {
		CLOSE_FD(_fd);
		_ipAddr = "0.0.0.0";
		_addr.sin_port = 0;
	}

	bool SocketAttr::isMulticastAddress(const std::string &address) {
		in_addr addr;
		if (::inet_pton(AF_INET, address.c_str(), &addr) != 1) {
			return false;
		}
		return (ntohl(addr.s_addr) & 0xF0000000u) == 0xE0000000u;
	}

	void SocketAttr::setupSocketStructure(const std::string_view ipAddr,
			const int port, const int ttl) {
		// fill in the socket structure with host information
		memset(&_addr, 0, sizeof(_addr));
		_addr.sin_family      = AF_INET;
		_addr.sin_addr.s_addr = inet_addr(ipAddr.data());
		_addr.sin_port        = htons(port);
		_ipAddr = ipAddr.data();
		_ttl = ttl;
	}

	void SocketAttr::setupSocketStructureWithAnyAddress(const int port, const int ttl) {
		// fill in the socket structure with host information
		memset(&_addr, 0, sizeof(_addr));
		_addr.sin_family      = AF_INET;
		_addr.sin_addr.s_addr = htonl(INADDR_ANY);
		_addr.sin_port        = htons(port);
		_ttl = ttl;
	}

	bool SocketAttr::setupSocketHandle(const int type, const int protocol) {
		if (_fd == -1) {
			_fd = ::socket(AF_INET, type, protocol);
			if (_fd == -1) {
				SI_LOG_PERROR("socket");
				return false;
			}

			const int val = 1;
			if (::setsockopt(_fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(int)) == -1) {
				SI_LOG_PERROR("setsockopt: SO_REUSEADDR");
				return false;
			}
			if (type == SOCK_DGRAM && _ttl > 0) {
				int ttl = _ttl;
				if (::setsockopt(_fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl)) == -1) {
					SI_LOG_PERROR("setsockopt: IP_MULTICAST_TTL");
					return false;
				}
				if (::setsockopt(_fd, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl)) == -1) {
					SI_LOG_PERROR("setsockopt: IP_TTL: @#1", ttl);
					return false;
				}
			}
		}
		return true;
	}

	bool SocketAttr::bind() {
		// bind the socket to the port number
		if (::bind(_fd, reinterpret_cast<sockaddr *>(&_addr), sizeof(_addr)) == -1) {
			SI_LOG_PERROR("bind");
			return false;
		}
		return true;
	}

	bool SocketAttr::listen(std::size_t backlog) {
		if (::listen(_fd, backlog) == -1) {
			SI_LOG_PERROR("listen");
			return false;
		}
		return true;
	}

	bool SocketAttr::connectTo() {
		if (::connect(_fd, reinterpret_cast<sockaddr *>(&_addr), sizeof(_addr)) == -1) {
			if (errno != ECONNREFUSED && errno != EINPROGRESS) {
				SI_LOG_PERROR("connect");
			}
			return false;
		}
		return true;
	}

	bool SocketAttr::acceptConnection(SocketClient &client, bool showLogInfo) {
		// check if we have a client?
		socklen_t addrlen = sizeof(client._addr);
		const int fdAccept = ::accept(_fd, reinterpret_cast<sockaddr *>(&client._addr), &addrlen);
		if (fdAccept >= 0) {

// @todo should 'client' handle this himself?

			// save connected file descriptor
			client.setFD(fdAccept);

			client.setSocketTimeoutInSec(1);

			client.setKeepAlive();

			const auto f = ::fcntl(fdAccept, F_GETFD);
			::fcntl(fdAccept, F_SETFD, f | O_NONBLOCK);

			// save client ip address
			client.setIPAddressOfSocket(inet_ntoa(client._addr.sin_addr));

			// Show who is connected
			if (showLogInfo) {
				SI_LOG_INFO("@#1 Connection from @#2 Port @#3 with fd: @#4", client.getProtocolString(),
					client.getIPAddressOfSocket(), ntohs(client._addr.sin_port), fdAccept);
			}
			return true;
		}
		return false;
	}

	int SocketAttr::getSocketPort() const {
		return ntohs(_addr.sin_port);
	}

	bool SocketAttr::sendData(const void *buf, std::size_t len, int flags) {
		base::MutexLock lock(_mutex);
		if (::send(_fd, buf, len, flags) == -1) {
			SI_LOG_PERROR("send");
			return false;
		}
		return true;
	}

	bool SocketAttr::writeData(const iovec *iov, const int iovcnt) {
		if (_fd == -1) {
			return false;
		}
		std::size_t remaining = 0;
		for (int i = 0; i < iovcnt; ++i) {
			remaining += iov[i].iov_len;
		}
		// Keep the lock during the whole write. A message that needs more than one
		// writev call (partial write) may never be interleaved with data from another thread.
		base::MutexLock lock(_mutex);
		// This copy is only made after a partial write, so we can skip what is already written
		std::vector<iovec> pending;
		std::size_t index = 0;
		const iovec *current = iov;
		int currentCnt = iovcnt;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (remaining > 0) {
			const ssize_t written = ::writev(_fd, current, currentCnt);
			if (written > 0) {
				remaining -= static_cast<std::size_t>(written);
				if (remaining == 0) {
					break;
				}
				// Partial write, continue with the part that is not yet written
				if (pending.empty()) {
					pending.assign(iov, iov + iovcnt);
				}
				std::size_t skip = static_cast<std::size_t>(written);
				while (skip > 0 && index < pending.size()) {
					iovec& v = pending[index];
					if (skip >= v.iov_len) {
						skip -= v.iov_len;
						++index;
					} else {
						v.iov_base = static_cast<unsigned char*>(v.iov_base) + skip;
						v.iov_len -= skip;
						skip = 0;
					}
				}
				current = pending.data() + index;
				currentCnt = static_cast<int>(pending.size() - index);
				continue;
			}
			if (written == -1 && errno == EINTR) {
				continue;
			}
			if (written == 0 || errno == EAGAIN) {
				// The send buffer is full (non-blocking socket) or the send timeout expired
				// (blocking socket). Wait until we can write again, but not forever.
				if (std::chrono::steady_clock::now() >= deadline) {
					errno = ETIMEDOUT;
					break;
				}
				pollfd pfd{};
				pfd.fd = _fd;
				pfd.events = POLLOUT;
				(void) ::poll(&pfd, 1, 1000);
				continue;
			}
			// Real error (EBADF, EPIPE, ECONNRESET, ...)
			break;
		}
		if (remaining == 0) {
			return true;
		}
		SI_LOG_PERROR("writeData: ");
		return false;
	}

	bool SocketAttr::sendDataTo(const void *buf, std::size_t len, int flags) {
		if (::sendto(_fd, buf, len, flags, reinterpret_cast<sockaddr *>(&_addr),
				   sizeof(_addr)) == -1) {
			const int err = errno;
			// A temporary error is only reported to the caller, it decides what to do with it
			if (err != EAGAIN && err != ENOBUFS && err != ENOMEM && err != EINTR) {
				SI_LOG_PERROR("sendto (fd: @#1)", _fd);
			}
			// Make sure the caller can still inspect the original error
			errno = err;
			return false;
		}
		return true;
	}

	ssize_t SocketAttr::recvDatafrom(void *buf, std::size_t len, int flags) {
		struct sockaddr_in si_other;
		socklen_t addrlen = sizeof(si_other);
		const ssize_t size = ::recvfrom(_fd, buf, len, flags, reinterpret_cast<sockaddr *>(&si_other), &addrlen);
		return size;
	}

	bool SocketAttr::isClosedByPeer() const {
		pollfd pfd{};
		pfd.fd = _fd;
		pfd.events = POLLRDHUP;
		return ::poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLRDHUP | POLLHUP | POLLERR)) != 0;
	}

	int SocketAttr::getFD() const {
		return _fd;
	}

	void SocketAttr::setFD(int fd) {
		_fd = fd;
	}

	void SocketAttr::setSocketTimeoutInSec(unsigned int timeout) {
		struct timeval tv;
		tv.tv_sec = timeout;
		tv.tv_usec = 0;

//		SI_LOG_DEBUG("Set Timeout to @#1 Sec (fd: @#2)", timeout, _fd);

		if (::setsockopt(_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(struct timeval))) {
			SI_LOG_PERROR("setsockopt: SO_RCVTIMEO");
		}
		if (::setsockopt(_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(struct timeval))) {
			SI_LOG_PERROR("setsockopt: SO_SNDTIMEO");
		}
	}

	void SocketAttr::setKeepAlive() {
		// /proc/sys/net/ipv4/tcp_keepalive_time
		// /proc/sys/net/ipv4/tcp_keepalive_intvl
		// /proc/sys/net/ipv4/tcp_keepalive_probes
		// sysctl -p
		int optval = 1;
		if (::setsockopt(_fd, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval)) == -1) {
			SI_LOG_PERROR("setsockopt: SO_KEEPALIVE");
		}
	}

	int SocketAttr::getNetworkSendBufferSize() const {
		int bufferSize;
		socklen_t optlen = sizeof(bufferSize);
		if (::getsockopt(_fd, SOL_SOCKET, SO_SNDBUF, &bufferSize, &optlen) == -1) {
			SI_LOG_PERROR("getsockopt: SO_SNDBUF");
			bufferSize = 0;
		}
		return bufferSize / 2;
	}

	bool SocketAttr::setNetworkSendBufferSize(int size) {
		if (::setsockopt(_fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof(size)) == -1) {
			SI_LOG_PERROR("setsockopt: SO_SNDBUF");
			return false;
		}
		return true;
	}

	bool SocketAttr::setNetworkReceiveBufferSize(int size) {
		if (::setsockopt(_fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) == -1) {
			SI_LOG_PERROR("setsockopt: SO_RCVBUF");
			return false;
		}
		return true;
	}
