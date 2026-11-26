/* SDT.cpp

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
#include <mpegts/SDT.h>
#include <Log.h>
#include <Unused.h>

#include <algorithm>

namespace mpegts {

// =============================================================================
//  -- mpegts::TableData -------------------------------------------------------
// =============================================================================

void SDT::clear() noexcept {
	_transportStreamID = 0;
	_networkID = 0;
	_sdtTable.clear();
	TableData::clear();
}

// =============================================================================
//  -- base::XMLSupport --------------------------------------------------------
// =============================================================================

void SDT::doAddToXML(std::string &xml) const {
	ADD_XML_ELEMENT(xml, "transportStreamID", _transportStreamID);
	ADD_XML_ELEMENT(xml, "networkID", _networkID);
	for (const auto& [serviceID, sdtData] : _sdtTable) {
		ADD_XML_BEGIN_ELEMENT(xml, "service");
			ADD_XML_ELEMENT(xml, "serviceID", DIGIT(serviceID, 6));
			ADD_XML_ELEMENT(xml, "networkName", sdtData.networkNameUTF8);
			ADD_XML_ELEMENT(xml, "channelName", sdtData.channelNameUTF8);
		ADD_XML_END_ELEMENT(xml, "service");
	}
}

void SDT::doFromXML(const std::string &UNUSED(xml)) {}

// =============================================================================
//  -- Other member functions --------------------------------------------------
// =============================================================================

void SDT::parse(const FeID id) {
	for (std::size_t secNr = 0; secNr < _numberOfSections; ++secNr) {
		TableData::Data tableData;
		if (getDataForSectionNumber(secNr, tableData)) {
			// 4 = CRC   8 = SDT Header from section length   16 = begin of the first service
			static constexpr std::size_t SERVICES_BEGIN = 16u;
			if (tableData.sectionLength < (4u + 8u) || tableData.data.size() < SERVICES_BEGIN) {
				continue;
			}
			const unsigned char* data = tableData.data.data();
			_transportStreamID = (data[ 8u] << 8u) | data[ 9u];
			_networkID         = (data[13u] << 8u) | data[14u];

//				SI_LOG_BIN_DEBUG(data, tableData.data.size(), "Frontend: @#1, SDT data", id);

			SI_LOG_INFO("Frontend: @#1, SDT - Section Length: @#2  Transport Stream ID: @#3  Version: @#4  secNr: @#5  lastSecNr: @#6  NetworkID: @#7  CRC: @#8",
				id, DIGIT(tableData.sectionLength, 4), _transportStreamID, tableData.version, tableData.secNr, tableData.lastSecNr, DIGIT(_networkID, 4), HEX(tableData.crc, 4));

			// Length of all the services, never go outside the collected data
			const std::size_t len = std::min(tableData.sectionLength - 4u - 8u,
				tableData.data.size() - SERVICES_BEGIN);

			// Skip to Service Description Table begin and iterate over entries
			const unsigned char* ptr = &data[SERVICES_BEGIN];
			for (std::size_t i = 0u; i + 5u <= len; ) {
				const int serviceID = (ptr[i + 0u] << 8u) | ptr[i + 1u];
				const int eit       =  ptr[i + 2u];
				const std::size_t descLength = ((ptr[i + 3u] & 0x0F) << 8u) | ptr[i + 4u];
				// The descriptors of this service start after the 5 bytes of the service entry
				const std::size_t descBegin = i + 5u;
				const std::size_t descEnd = std::min(descBegin + descLength, len);
				Data sdtData;
				bool found = false;
				for (std::size_t j = descBegin; j + 2u <= descEnd; ) {
					const unsigned char tag = ptr[j];
					const std::size_t tagLength = ptr[j + 1u];
					const std::size_t next = j + 2u + tagLength;
					if (next > descEnd) {
						// Damaged descriptor
						break;
					}
					if (tag == 0x48 && tagLength >= 3u) {
						// Service Descriptor: service type, service provider name and service name
						const std::size_t providerPos = j + 3u;
						const std::size_t providerLength = ptr[providerPos];
						const std::size_t namePos = providerPos + 1u + providerLength;
						if (namePos < next) {
							const std::size_t nameLength = ptr[namePos];
							if (namePos + 1u + nameLength <= next) {
								copyToUTF8(sdtData.networkNameUTF8, &ptr[providerPos + 1u], providerLength);
								copyToUTF8(sdtData.channelNameUTF8, &ptr[namePos + 1u], nameLength);
								found = true;
							}
						}
					}
					// Goto next descriptor
					j = next;
				}
				if (found) {
					SB_LOG_INFO(MPEGTS_TABLES, "Frontend: @#1,  serviceID: @#2 - @#3  EIT: @#4  NetworkName: @#5  ChannelName: @#6",
						id, HEX(serviceID, 4), DIGIT(serviceID, 5), HEX(eit, 2), sdtData.networkNameUTF8, sdtData.channelNameUTF8);
					_sdtTable[serviceID] = sdtData;
				}
				// Goto next Service Description entry
				i = descBegin + descLength;
			}
		}
	}
}

SDT::Data SDT::getSDTDataFor(const int progID) const {
	SDT::Data data;
	auto s = _sdtTable.find(progID);
	if (s != _sdtTable.end()) {
		return s->second;
	}
	return { "Not Found", "Not Found" };
}

}
