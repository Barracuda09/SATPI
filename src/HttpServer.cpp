/* HttpServer.cpp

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
#include <HttpServer.h>

#include <base/XMLSupport.h>
#include <Log.h>
#include <Utils.h>
#include <Properties.h>
#include <Stream.h>
#include <StreamManager.h>
#include <socket/SocketClient.h>
#include <StringConverter.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <sstream>

namespace {

/// Get the real path of the requested file (relative to the root) when that file exists
/// and is inside the root, else an empty string. '..' and symbolic links are resolved,
/// so a request can never read a file outside of the root (the web path).
std::string resolveInside(const std::string &root, const std::string &file) {
	// A NUL would cut off the path in the system calls
	if (file.find('\0') != std::string::npos) {
		return std::string();
	}
	char rootReal[PATH_MAX];
	char fileReal[PATH_MAX];
	if (::realpath(root.c_str(), rootReal) == nullptr ||
			::realpath((root + "/" + file).c_str(), fileReal) == nullptr) {
		return std::string();
	}
	const std::string rootPath(rootReal);
	const std::string filePath(fileReal);
	// The file must be below the root: same start and then a '/' (so /web2 is not inside /web)
	const bool inside = filePath.size() > rootPath.size() &&
		filePath.compare(0, rootPath.size(), rootPath) == 0 &&
		(rootPath.back() == '/' || filePath[rootPath.size()] == '/');
	return inside ? filePath : std::string();
}

/// Does the request have the header 'X-Requested-With: SatPI'? A page of another site can not
/// add a header like this to a request without our permission (the browser first asks the
/// server with an OPTIONS request, which SatPI does not allow), so this stops a request that
/// is made by a page of another site (CSRF).
bool hasRequestedWithHeader(const SocketClient &client) {
	const std::string msg = client.getRawMessage();
	// Only look at the headers (not at the content) and ignore the case
	std::string headers = msg.substr(0, msg.find("\r\n\r\n"));
	std::transform(headers.begin(), headers.end(), headers.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return headers.find("\r\nx-requested-with: satpi") != std::string::npos;
}

}

HttpServer::HttpServer(
	base::XMLSupport &xml,
	StreamManager &streamManager,
	const Properties &properties) :
	ThreadBase("HTTP Server"),
	HttpcServer(20, "HTTP", streamManager, properties),
	_xml(xml) {}

HttpServer::~HttpServer() {
	terminateThread();
}

void HttpServer::initialize(
		int port,
		bool nonblock) {
	HttpcServer::initialize(port, nonblock);
	startThread();
}

void HttpServer::threadEntry() {
	SI_LOG_INFO("Setting up HTTP server");

	while (running()) {
		// call poll with a timeout of 500 ms
		poll(500);
	}
	SI_LOG_INFO("Stopping HTTP server");
}

std::size_t HttpServer::readFile(const char *filePath, std::string &data) const {
	try {
		std::ifstream file;
		file.open(filePath);
		if (file.is_open()) {
			data = std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			file.close();
			return data.size();
		}
	} catch (...) {
		// Eat this exception
	}
	SI_LOG_ERROR("Unable to read from File: @#1", filePath);
	return 0;
}

bool HttpServer::methodPost(SocketClient &client) {
	const std::string file = client.getRequestedFile();
	std::string htmlBody;
	bool exitRequest = false;
	bool restartRequest = false;
	if (file == "/STOP" || file == "/RESTART") {
		// Stop and restart need a POST with the header 'X-Requested-With: SatPI', this
		// is what the Web-GUI sends. A page of another site can not send it.
		if (hasRequestedWithHeader(client)) {
			if (file == "/STOP") {
				exitRequest = true;
				getHtmlBodyWithContent(htmlBody, HTML_NO_RESPONSE, "", CONTENT_TYPE_HTML, 0, 0);
			} else {
				restartRequest = true;
				getHtmlBodyWithContent(htmlBody, HTML_RESET_CONTENT, "", CONTENT_TYPE_HTML, 0, 0);
			}
		} else {
			SI_LOG_ERROR("Client: @#1 requested @#2 without the header 'X-Requested-With: SatPI', refused",
				client.getIPAddressOfSocket(), file);
			getHtmlBodyWithContent(htmlBody, HTML_FORBIDDEN, "", CONTENT_TYPE_HTML, 0, 0);
		}
	} else if (file == "/SatPI.xml") {
		// Changing the settings needs the same header as stop and restart (see above), so a page
		// of another site can not change the settings of SatPI.
		if (hasRequestedWithHeader(client)) {
			const std::string content = client.getContentFrom();
			if (!content.empty()) {
				_xml.fromXML(content);
			}
			getHtmlBodyWithContent(htmlBody, HTML_NO_RESPONSE, "", CONTENT_TYPE_HTML, 0, 0);
		} else {
			SI_LOG_ERROR("Client: @#1 posted @#2 without the header 'X-Requested-With: SatPI', refused",
				client.getIPAddressOfSocket(), file);
			getHtmlBodyWithContent(htmlBody, HTML_FORBIDDEN, "", CONTENT_TYPE_HTML, 0, 0);
		}
	} else {
		// Any other POST is ignored
		getHtmlBodyWithContent(htmlBody, HTML_NO_RESPONSE, "", CONTENT_TYPE_HTML, 0, 0);
	}

	// send 'htmlBody' to client
	if (!client.sendData(htmlBody.data(), htmlBody.size(), 0)) {
		SI_LOG_ERROR("Send htmlBody failed");
		return false;
	}
	// check did we have stop request
	if (exitRequest) {
		_properties.setExitApplication();
	}
	if (restartRequest) {
		_properties.setRestartApplication();
	}
	return true;
}

bool HttpServer::methodGet(SocketClient &client, bool headOnly) {
	std::string htmlBody;
	std::string docType;
	int docTypeSize = 0;

	// Parse what to get
	if (client.isRootFile()) {
		static const char* HTML_MOVED = "<html>\r\n"                           \
		                               "<head>\r\n"                            \
		                               "<title>Page is moved</title>\r\n"      \
		                               "</head>\r\n"                           \
		                               "<body>\r\n"                            \
		                               "<h1>Moved</h1>\r\n"                    \
		                               "<p>This page is moved:\r\n"            \
		                               "<a href=\"@#1:@#2/@#3\">link</a>.</p>\r\n"\
		                               "</body>\r\n"                           \
		                               "</html>";
		docType = StringConverter::stringFormat(HTML_MOVED, _properties.getIpAddress(), _properties.getHttpPort(), "index.html");
		docTypeSize = docType.size();

		getHtmlBodyWithContent(htmlBody, HTML_MOVED_PERMA, "/index.html", CONTENT_TYPE_XML, docTypeSize, 0);
	} else {
		std::string file = client.getRequestedFile();
		if (!file.empty()) {
			// remove first '/'?
			if (file[0] == '/') {
				file.erase(0, 1);
			}

			// Check if there is an '.eot?' in the URI as part of an IE fix?
			const std::string::size_type found = file.find(".eot?");
			if (found != std::string::npos) {
				file.erase(found + 4, 1);
			}

			if (file == "SatPI.xml") {
				_xml.addToXML(docType);
				docTypeSize = docType.size();
				getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_XML, docTypeSize, 0);
			} else if (file == "log.json") {
				docType = Log::makeJSON();
				docTypeSize = docType.size();
				getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_JSON, docTypeSize, 0);
			} else if (const std::string filePath = resolveInside(_properties.getWebPath(), file);
					!filePath.empty() && (docTypeSize = readFile(filePath.data(), docType))) {
				if (file.find(".xml") != std::string::npos) {
					// check if the request is the SAT>IP description xml then fill in the server version, UUID,
					// XSatipM3U, presentationURL and tuner string
					if (docType.find("urn:ses-com:device") != std::string::npos) {
						if (_requestedLog.allow(client.getIPAddressOfSocket() + " " + file)) {
							SI_LOG_DEBUG("Client: @#1 requested @#2", client.getIPAddressOfSocket(), file);
						}
						// check did we get our desc.xml (we assume there are some @#1 in there)
						if (docType.find("@#1") != std::string::npos) {
							// @todo 'presentationURL' change this later
							const std::string presentationURL = StringConverter::stringFormat("http://@#1:@#2/",
									_properties.getIpAddress(),
									std::to_string(_properties.getHttpPort()));
							const std::string modelName = StringConverter::stringFormat("SatPI Server (@#1)", _properties.getIpAddress());
							const std::string newDocType = StringConverter::stringFormat(docType.data(),
								modelName, _properties.getUPnPVersion(), _properties.getUUID(), presentationURL,
								_streamManager.getXMLDeliveryString(), _properties.getXSatipM3U());
							docType = newDocType;
							docTypeSize = docType.size();
						}
					}
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_XML, docTypeSize, 0, _properties.getRtspPort());
				} else if (file.find(".html") != std::string::npos) {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_HTML, docTypeSize, 0);
				} else if (file.find(".json") != std::string::npos) {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_JSON, docTypeSize, 0);
				} else if (file.find(".js") != std::string::npos) {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_JS, docTypeSize, 0);
				} else if (file.find(".css") != std::string::npos) {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_CSS, docTypeSize, 0);
				} else if (file.find(".m3u") != std::string::npos) {
					if (_requestedLog.allow(client.getIPAddressOfSocket() + " " + file)) {
						SI_LOG_DEBUG("Client: @#1 requested @#2", client.getIPAddressOfSocket(), file);
					}
					// did we read our *.m3u, we assume there are some @#1
					if (docType.find("@#1") != std::string::npos) {
						const std::string rtsp = StringConverter::stringFormat("@#1:@#2",
								_properties.getIpAddress(), std::to_string(_properties.getRtspPort()));
						const std::string http = StringConverter::stringFormat("@#1:@#2",
								_properties.getIpAddress(), std::to_string(_properties.getHttpPort()));
						std::stringstream docTypeStream(docType);
						docType.clear();
						for (std::string line; std::getline(docTypeStream, line); ) {
							line += "\n";
							if (line.find("@#1") == std::string::npos) {
								docType += line;
								continue;
							}
							if (line.find("rtsp://") != std::string::npos) {
								docType += StringConverter::stringFormat(line.data(), rtsp);
							} else if (line.find("http://") != std::string::npos) {
								docType += StringConverter::stringFormat(line.data(), http);
							}
						}
						docTypeSize = docType.size();
					}
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_VIDEO, docTypeSize, 0);
				} else if ((file.find(".png") != std::string::npos) ||
				           (file.find(".ico") != std::string::npos)) {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_PNG, docTypeSize, 0);
				} else {
					getHtmlBodyWithContent(htmlBody, HTML_OK, file, CONTENT_TYPE_HTML, docTypeSize, 0);
				}
			} else {
				file = _properties.getWebPath() + "/" + "404.html";
				docTypeSize = readFile(file.data(), docType);
				// No location, that would tell where the web path is
				getHtmlBodyWithContent(htmlBody, HTML_NOT_FOUND, "", CONTENT_TYPE_HTML, docTypeSize, 0);
			}
		}
	}
	// send something?
	if (htmlBody.size() > 0) {
		// send 'htmlBody' to client
		if (!client.sendData(htmlBody.data(), htmlBody.size(), 0)) {
			SI_LOG_ERROR("Send htmlBody failed");
			return false;
		}
		// send 'docType' to client if needed
		if (!headOnly && docTypeSize > 0) {
			if (!client.sendData(docType.data(), docTypeSize, 0)) {
				SI_LOG_ERROR("Send docType failed");
				return false;
			}
		}
		return true;
	}
	return false;
}
