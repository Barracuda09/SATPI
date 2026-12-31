/* HttpcServer.cpp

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
#include <HttpcServer.h>

#include <base/StopWatch.h>
#include <Log.h>
#include <Properties.h>
#include <Stream.h>
#include <output/StreamClient.h>
#include <StreamManager.h>
#include <StringConverter.h>
#include <socket/SocketClient.h>

#include <stdio.h>
#include <stdlib.h>
#include <cstdlib>
#include <fcntl.h>

extern const char* const satpi_version;

const char* HttpcServer::HTML_BODY_WITH_CONTENT =
	"@#1 @#2\r\n" \
	"Server: @#8\r\n" \
	"Location: @#3\r\n" \
	"CSeq: @#4\r\n" \
	"cache-control: no-cache\r\n" \
	"Content-Type: @#5\r\n" \
	"Content-Length: @#6\r\n" \
	"@#7" \
	"\r\n";

const char* HttpcServer::HTML_BODY_NO_CONTENT =
	"@#1 @#2\r\n" \
	"Server: @#6\r\n" \
	"Location: @#3\r\n" \
	"CSeq: @#4\r\n" \
	"cache-control: no-cache\r\n" \
	"Content-Type: @#5\r\n" \
	"\r\n";

const std::string HttpcServer::HTML_PROTOCOL_RTSP_VERSION = "RTSP/1.0";
const std::string HttpcServer::HTML_PROTOCOL_HTTP_VERSION = "HTTP/1.1";

const std::string HttpcServer::HTML_OK                  = "200 OK";
const std::string HttpcServer::HTML_NO_RESPONSE         = "204 No Response";
const std::string HttpcServer::HTML_RESET_CONTENT       = "205 Reset Content";
const std::string HttpcServer::HTML_NOT_FOUND           = "404 Not Found";
const std::string HttpcServer::HTML_FORBIDDEN           = "403 Forbidden";
const std::string HttpcServer::HTML_MOVED_PERMA         = "301 Moved Permanently";
const std::string HttpcServer::HTML_INTERNAL_ERROR      = "500 Internal Server Error";
const std::string HttpcServer::HTML_SESSION_NOT_FOUND   = "454 Session Not Found";
const std::string HttpcServer::HTML_SERVICE_UNAVAILABLE = "503 Service Unavailable";

//const std::string HttpcServer::CONTENT_TYPE_XML         = "application/xml; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_JSON        = "application/json; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_JS          = "application/javascript; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_XML         = "text/xml; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_HTML        = "text/html; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_CSS         = "text/css; charset=UTF-8";
const std::string HttpcServer::CONTENT_TYPE_PNG         = "image/png";
const std::string HttpcServer::CONTENT_TYPE_ICO         = "image/x-icon";
const std::string HttpcServer::CONTENT_TYPE_VIDEO       = "video/MP2T";
const std::string HttpcServer::CONTENT_TYPE_TEXT        = "text/parameters";

HttpcServer::HttpcServer(
		int maxClients,
		const std::string& protocol,
		StreamManager& streamManager,
		const Properties& properties) :
		TcpSocket(maxClients, protocol),
		_streamManager(streamManager),
		_properties(properties) {}

void HttpcServer::initialize(
		int port,
		bool nonblock) {
	TcpSocket::initialize(_properties.getBindIPAddress(), port, nonblock);
}

void HttpcServer::getHtmlBodyWithContent(std::string &htmlBody,
		const std::string &html, const std::string &location,
		const std::string &contentType, std::size_t docTypeSize,
		std::size_t cseq, const unsigned int rtspPort) const {
	// Check do we need to add TvHeadend specific "X-SATIP-RTSP-Port"
	const std::string satipRtspPort = (rtspPort == 0) ? "" :
		StringConverter::stringFormat("X-SATIP-RTSP-Port: @#1\r\n", rtspPort);

	htmlBody = StringConverter::stringFormat(HTML_BODY_WITH_CONTENT,
		getProtocolVersionString(), html, location, cseq, contentType,
		docTypeSize, satipRtspPort, getServerString());
}

void HttpcServer::getHtmlBodyNoContent(std::string &htmlBody, const std::string &html,
		const std::string &location, const std::string &contentType, std::size_t cseq) const {
	htmlBody = StringConverter::stringFormat(HTML_BODY_NO_CONTENT, getProtocolVersionString(), html,
		location, cseq, contentType, getServerString());
}

bool HttpcServer::process(SocketClient &client) {

//	SI_LOG_DEBUG("@#1 HTML data from client @#2: @#3",
//		client.getProtocol(), client.getIPAddressOfSocket(), client.getRawMessage());

	// parse HTML
	const std::string method = client.getMethod();
	const std::string protocol = client.getProtocol();
	if (method.empty() || protocol.empty()) {
		SI_LOG_ERROR("Unknown Data: @#1", client.getRawMessage());
		return false;
	}
	if (protocol == "RTSP") {
		processStreamingRequest(client);
	} else if (protocol == "HTTP") {
		if (method == "GET" || method == "HEAD") {
			if (client.hasTransportParameters()) {
				processStreamingRequest(client);
			} else {
				methodGet(client, method == "HEAD");
			}
		} else if (method == "POST") {
			methodPost(client);
		} else {
			SI_LOG_ERROR("Unknown HTML message: @#1", client.getRawMessage());
			return false;
		}
	} else {
		SI_LOG_ERROR("@#1: Unknown HTML protocol: @#2", protocol, client.getRawMessage());
		return false;
	}
	return true;
}

void HttpcServer::processStreamingRequest(SocketClient &client) {
	base::StopWatch sw;
	sw.start();
	SI_LOG_DEBUG("@#1 Stream data from client @#2 with IP @#3 on Port @#4: @#5",
		client.getProtocolString(), "None", client.getIPAddressOfSocket(),
		client.getSocketPort(), client.getRawMessage());

	HeaderVector headers = client.getHeaders();
	TransportParamVector params = client.getTransportParameters();

	// Save clients seq number, 0 when it is not a usable number
	const std::string fieldCSeq = headers.getFieldParameter("CSeq");
	int cseq = 0;
	StringConverter::toInt(fieldCSeq, cseq);
	// Save sessionID and StreamID
	const std::string sessionID = headers.getFieldParameter("Session");
	const StreamID streamID = params.getIntParameter("stream");
	// Find the FeID with requesed StreamID
	const auto [feIndex, feID] = _streamManager.findFrontendIDWithStreamID(streamID);

	const std::string method = client.getMethod();
	const bool supported = method == "OPTIONS" || method == "DESCRIBE" || method == "SETUP" ||
		method == "PLAY" || method == "TEARDOWN";
	const bool rtsp = getProtocolString() == "RTSP";
	const std::string require = headers.getFieldParameter("Require");
	// The media types are not case sensitive (Application/SDP is the same as application/sdp)
	const std::string accept = StringConverter::stringToLower(headers.getFieldParameter("Accept"));
	static const char* RTSP_ERROR =
		"RTSP/1.0 @#1\r\n" \
		"Server: satpi/@#2\r\n" \
		"CSeq: @#3\r\n" \
		"@#4" \
		"\r\n";
	std::string httpcReply;
	if (rtsp && client.getProtocolVersion() != "1.0") {
		SI_LOG_ERROR("@#1: RTSP version not supported: @#2", method, client.getRawMessage());
		httpcReply = StringConverter::stringFormat(RTSP_ERROR, "505 RTSP Version Not Supported",
			satpi_version, cseq, "");
	} else if (rtsp && !require.empty()) {
		SI_LOG_ERROR("@#1: Option not supported: @#2", method, client.getRawMessage());
		httpcReply = StringConverter::stringFormat(RTSP_ERROR, "551 Option Not Supported",
			satpi_version, cseq, "Unsupported: " + require + "\r\n");
	} else if (rtsp && !supported) {
		SI_LOG_ERROR("@#1: Method not implemented: @#2", method, client.getRawMessage());
		httpcReply = StringConverter::stringFormat(RTSP_ERROR, "501 Not Implemented",
			satpi_version, cseq, "Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN\r\n");
	} else if (rtsp && method == "DESCRIBE" && !accept.empty() &&
			accept.find("application/sdp") == std::string::npos &&
			accept.find("application/*") == std::string::npos &&
			accept.find("*/*") == std::string::npos) {
		// DESCRIBE only has a SDP reply
		SI_LOG_ERROR("@#1: Not acceptable: @#2", method, client.getRawMessage());
		httpcReply = StringConverter::stringFormat(RTSP_ERROR, "406 Not Acceptable",
			satpi_version, cseq, "");
	} else if (sessionID.empty() && method == "OPTIONS") {
		static const char* RTSP_OPTIONS_OK =
			"RTSP/1.0 200 OK\r\n" \
			"Server: satpi/@#1\r\n" \
			"CSeq: @#2\r\n" \
			"Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN\r\n" \
			"\r\n";
		httpcReply = StringConverter::stringFormat(RTSP_OPTIONS_OK, satpi_version, cseq);
	} else if (sessionID.empty() && method == "DESCRIBE") {
		methodDescribe("", cseq, feIndex, httpcReply);
	} else if (method != "TEARDOWN" && !isTransportAllowed(client)) {
		// Refuse this before a stream (and so a frontend) is reserved for it. This is for every
		// request that is processed (a SETUP, but also a PLAY can have a 'Transport' header),
		// only a TEARDOWN is always allowed, so a client can always end its session.
		SI_LOG_ERROR("@#1 Client @#2: The destination of the multicast stream is not a multicast address, refused",
			client.getProtocolString(), client.getIPAddressOfSocket());
		static const std::string content("Out-of-Range: destination\r\n");
		getHtmlBodyWithContent(httpcReply, HTML_FORBIDDEN, "", CONTENT_TYPE_TEXT, content.size(), cseq);
		httpcReply += content;
	} else {
		const auto [stream, streamClient] = _streamManager.findStreamAndClientFor(client);
		if (stream != nullptr) {
			stream->processStreamingRequest(client, streamClient);

			// Check the Method
			if (method == "GET") {
				stream->update(streamClient);
				const std::string multicast = params.getParameter("multicast");
				if (multicast.empty()) {
					getHtmlBodyNoContent(httpcReply, HTML_OK, "", CONTENT_TYPE_VIDEO, 0);
				} else {
					const std::string content("Stream: Setup done\r\n");
					getHtmlBodyWithContent(httpcReply, HTML_OK, "", CONTENT_TYPE_TEXT, content.size(), 0);
					httpcReply += content;
				}
			} else if (method == "SETUP") {
				httpcReply = streamClient->getSetupMethodReply(stream->getStreamID());

				if (!stream->update(streamClient)) {
					// the frontend could not be opened or tuned, send 500 error
					getHtmlBodyNoContent(httpcReply, HTML_INTERNAL_ERROR, "", CONTENT_TYPE_VIDEO, cseq);
					stream->teardown(streamClient);
				} else if (sessionID.empty() && client.isClosedByPeer()) {
					// The client did not wait for the reply, so it does not know this new session.
					// (A client that only closed its sending side looks the same)
					SI_LOG_INFO("Client @#1 is gone before the reply of SETUP", client.getIPAddressOfSocket());
					getHtmlBodyNoContent(httpcReply, HTML_INTERNAL_ERROR, "", CONTENT_TYPE_VIDEO, cseq);
					stream->teardown(streamClient);
				}
			} else if (method == "PLAY") {
				httpcReply = streamClient->getPlayMethodReply(stream->getStreamID(), getRtspAddress());

				if (!stream->update(streamClient)) {
					// the frontend could not be opened or tuned, send 500 error
					getHtmlBodyNoContent(httpcReply, HTML_INTERNAL_ERROR, "", CONTENT_TYPE_VIDEO, cseq);
					stream->teardown(streamClient);
				}
			} else if (method == "TEARDOWN") {
				httpcReply = streamClient->getTeardownMethodReply();
				stream->teardown(streamClient);
			} else if (method == "OPTIONS") {
				httpcReply = streamClient->getOptionsMethodReply();
			} else if (method == "DESCRIBE") {
				methodDescribe(sessionID, cseq, feIndex, httpcReply);
			} else {
				// method not supported
				SI_LOG_ERROR("@#1: Method not allowed: @#2", method, client.getRawMessage());
			}
		} else if (!sessionID.empty()) {
			// the session is gone, for example after a timeout, so the client can make a new one
			getHtmlBodyNoContent(httpcReply, HTML_SESSION_NOT_FOUND, "", CONTENT_TYPE_TEXT, cseq);
		} else {
			// something wrong here... send 503 error with 'No-More: frontends'
			static const std::string content("No-More: frontends\r\n");
			getHtmlBodyWithContent(httpcReply, HTML_SERVICE_UNAVAILABLE, "", CONTENT_TYPE_TEXT, content.size(), cseq);
			httpcReply += content;
		}
	}
	const unsigned long time = sw.getIntervalMS();
	SI_LOG_DEBUG("Send reply in @#1 ms\r\n@#2", time, httpcReply);
	if (!client.sendData(httpcReply.data(), httpcReply.size(), MSG_NOSIGNAL)) {
		SI_LOG_ERROR("Send Streaming reply failed");
	}
}

bool HttpcServer::isTransportAllowed(const SocketClient &client) const {
	if (client.getMethod() == "GET") {
		// HTTP with a multicast stream, format: multicast=IP_ADDR,RTP_PORT,RTCP_PORT,TTL
		const std::string multicast = client.getTransportParameters().getParameter("multicast");
		if (!multicast.empty()) {
			const StringVector multiParam = StringConverter::split(multicast, ",");
			return !multiParam.empty() && SocketAttr::isMulticastAddress(multiParam[0]);
		}
	}
	// RTSP: every request in a session is processed with its 'Transport' header
	HeaderVector headers = client.getHeaders();
	const std::string transport = headers.getFieldParameter("Transport");
	if (transport.find("multicast") != std::string::npos) {
		// The SAT>IP specification has no 'destination' in a SETUP request (the server chooses the
		// address), so none is fine. SatPI also takes one of the client, but only a multicast one.
		const std::string dest = headers.getStringFieldParameter("Transport", "destination");
		return dest.empty() || SocketAttr::isMulticastAddress(dest);
	}
	return true;
}

std::string HttpcServer::getRtspAddress() const {
	static constexpr unsigned int DEFAULT_RTSP_PORT = 554;
	const unsigned int port = _properties.getRtspPort();
	if (port == DEFAULT_RTSP_PORT) {
		return _properties.getIpAddress();
	}
	return StringConverter::stringFormat("@#1:@#2", _properties.getIpAddress(), std::to_string(port));
}

const std::string &HttpcServer::getServerString() const {
	// The HTTP server does not tell a version. RTSP keeps the string as it was, because
	// a RTSP client could use it.
	static const std::string HTTP_SERVER = "SatPI";
	static const std::string RTSP_SERVER = "SatPI WebServer v0.1";
	return (getProtocolString() == "RTSP") ? RTSP_SERVER : HTTP_SERVER;
}

const std::string &HttpcServer::getProtocolVersionString() const {
	if (getProtocolString() == "RTSP") {
		return HTML_PROTOCOL_RTSP_VERSION;
	} else {
		return HTML_PROTOCOL_HTTP_VERSION;
	}
}
