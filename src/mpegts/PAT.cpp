/* PAT.cpp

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
#include <mpegts/PAT.h>
#include <Log.h>
#include <Unused.h>

namespace mpegts {

// =============================================================================
//  -- mpegts::TableData -------------------------------------------------------
// =============================================================================

void PAT::clear() noexcept {
	_tid = 0;
	_pmtPidTable.clear();
	TableData::clear();
}

// =============================================================================
//  -- base::XMLSupport --------------------------------------------------------
// =============================================================================

void PAT::doAddToXML(std::string &xml) const {
	// The transport stream ID is 0 as long as there is no PAT received (also when it is empty)
	ADD_XML_ELEMENT(xml, "transportStreamID", _tid);
	for (const auto& [pid, _] : _pmtPidTable) {
		ADD_XML_ELEMENT(xml, "pmt", pid);
	}
}

void PAT::doFromXML(const std::string &UNUSED(xml)) {}

// =============================================================================
//  -- Other member functions --------------------------------------------------
// =============================================================================

void PAT::parse(const FeID id) {
	Data tableData;
	if (getDataForSectionNumber(0, tableData)) {
		const unsigned char* data = tableData.data.data();
		_tid =  (data[8u] << 8) | data[9u];

//		SI_LOG_BIN_DEBUG(data, tableData.data.size(), "Frontend: @#1, PAT data", id);

		SI_LOG_INFO("Frontend: @#1, PAT - Section Length: @#2  TID: @#3  Version: @#4  secNr: @#5 lastSecNr: @#6  CRC: @#7",
			id, DIGIT(tableData.sectionLength, 4), _tid, tableData.version, tableData.secNr, tableData.lastSecNr, HEX(tableData.crc, 4));

		// 4 = CRC  5 = PAT Table begin from section length
		const size_t len = tableData.sectionLength - 4u - 5u;

		// skip to Table begin and iterate over entries
		const unsigned char* ptr = &data[13u];
		for (size_t i = 0u; i < len; i += 4u) {
			// Get PAT entry
			const int prognr =  (ptr[i + 0u] << 8) | ptr[i + 1u];
			const int pid    = ((ptr[i + 2u] & 0x1F) << 8) | ptr[i + 3u];
			if (prognr == 0u) {
				SB_LOG_INFO(MPEGTS_TABLES, "Frontend: @#1, PAT: Prog NR: @#2 - @#3  NIT PID: @#4",
					id, HEX(prognr, 4), DIGIT(prognr, 5), DIGIT(pid, 4));
			} else {
				SB_LOG_INFO(MPEGTS_TABLES, "Frontend: @#1, PAT: Prog NR: @#2 - @#3  PMT PID: @#4",
					id, HEX(prognr, 4), DIGIT(prognr, 5), DIGIT(pid, 4));
				_pmtPidTable[pid] = true;
			}
		}
	}
}

}
