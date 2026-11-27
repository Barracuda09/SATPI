/* Generator.cpp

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
#include <mpegts/Generator.h>

#include <Log.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <utility>

namespace mpegts {

// =============================================================================
//  -- Static constexpr variables ----------------------------------------------
// =============================================================================

namespace {

using Bytes = std::vector<unsigned char>;

/// 0xFF01 is in the range that is reserved for private use of the (original) network ID
constexpr unsigned int NETWORK_ID = 0xFF01;
constexpr unsigned int ORIGINAL_NETWORK_ID = 0xFF01;

/// The ID of the Transport Stream that is generated (the 'scan' frequency), the
/// Transport Streams of the translated frequencies get the next IDs
constexpr unsigned int SCAN_TRANSPORT_STREAM_ID = 0x0001;

const std::string NETWORK_NAME = "SatPI";

/// Interval to repeat the tables. For the NIT and SDT this is shorter than the specification
/// (10 s and 2 s), so a client that scans does not need to wait that long
constexpr std::chrono::milliseconds PAT_INTERVAL(100);
constexpr std::chrono::milliseconds SDT_INTERVAL(500);
constexpr std::chrono::milliseconds NIT_INTERVAL(1000);

/// Maximum number of Transport Streams in one NIT section (a section can be 1024 bytes)
constexpr std::size_t MAX_TRANSPORT_STREAMS_PER_NIT_SECTION = 40;

/// Do not collect more than this number of TS packets that are not sent
constexpr std::size_t MAX_PENDING_PACKETS = 128;

// The M3U file has no information about the parameters of a frequency, so these are used
// (they are not used for the translation itself, only a client may use them for tuning).
/// DVB-C: Symbol rate in ksymbols/s, 256-QAM and Reed-Solomon (204/188) outer FEC
constexpr unsigned int DVBC_SYMBOL_RATE = 6900;
constexpr unsigned int DVBC_MODULATION_256QAM = 0x05;
constexpr unsigned int DVBC_FEC_OUTER_RS_204_188 = 0x02;
/// DVB-S2: Symbol rate in ksymbols/s, horizontal, QPSK, roll-off 0.35, FEC 3/4 and 19.2E
constexpr unsigned int DVBS2_SYMBOL_RATE = 27500;
constexpr unsigned int DVBS2_ORBITAL_POSITION = 0x0192;
constexpr unsigned int DVBS2_POLARISATION_HORIZONTAL = 0;
constexpr unsigned int DVBS2_ROLL_OFF_035 = 0;
constexpr unsigned int DVBS2_MODULATION_QPSK = 1;
constexpr unsigned int DVBS2_FEC_3_4 = 3;
/// No convolutional coding / FEC inner not defined
constexpr unsigned int FEC_INNER_NONE = 0x0F;

// =============================================================================
//  -- Static functions --------------------------------------------------------
// =============================================================================

void put16(Bytes &bytes, const unsigned int value) {
	bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
	bytes.push_back(static_cast<unsigned char>(value & 0xFF));
}

void put32(Bytes &bytes, const uint32_t value) {
	put16(bytes, value >> 16);
	put16(bytes, value & 0xFFFF);
}

/// Convert the value to (packed) BCD with the given number of digits
/// @retval false the value does not fit in this number of digits
bool toBCD(uint64_t value, const int digits, uint32_t &bcd) {
	bcd = 0;
	for (int i = 0; i < digits; ++i) {
		bcd |= static_cast<uint32_t>(value % 10) << (4 * i);
		value /= 10;
	}
	return value == 0;
}

/// Make the delivery system descriptor for the frequency (in MHz)
/// @retval false the frequency can not be used in this delivery system
bool makeDeliveryDescriptor(
		const Generator::DeliverySystem system,
		const double freqMHz,
		Bytes &descriptor) {
	descriptor.clear();
	if (freqMHz <= 0.0) {
		return false;
	}
	uint32_t freqBCD = 0;
	uint32_t symbolRateBCD = 0;
	switch (system) {
		case Generator::DeliverySystem::DVB_C:
			// Cable delivery system descriptor, frequency in MHz (4 digits and 4 decimals)
			// and symbol rate in Msymbols/s (3 digits and 4 decimals)
			if (!toBCD(static_cast<uint64_t>(std::llround(freqMHz * 10000.0)), 8, freqBCD) ||
					!toBCD(static_cast<uint64_t>(DVBC_SYMBOL_RATE) * 10u, 7, symbolRateBCD)) {
				return false;
			}
			descriptor.push_back(0x44);
			descriptor.push_back(11);
			put32(descriptor, freqBCD);
			descriptor.push_back(0xFF);                                       // reserved
			descriptor.push_back(static_cast<unsigned char>(0xF0 | DVBC_FEC_OUTER_RS_204_188));
			descriptor.push_back(static_cast<unsigned char>(DVBC_MODULATION_256QAM));
			put32(descriptor, (symbolRateBCD << 4) | FEC_INNER_NONE);
			return true;
		case Generator::DeliverySystem::DVB_S2:
			// Satellite delivery system descriptor, frequency in GHz (3 digits and 5 decimals)
			// and symbol rate in Msymbols/s (3 digits and 4 decimals)
			if (!toBCD(static_cast<uint64_t>(std::llround(freqMHz * 100.0)), 8, freqBCD) ||
					!toBCD(static_cast<uint64_t>(DVBS2_SYMBOL_RATE) * 10u, 7, symbolRateBCD)) {
				return false;
			}
			descriptor.push_back(0x43);
			descriptor.push_back(11);
			put32(descriptor, freqBCD);
			put16(descriptor, DVBS2_ORBITAL_POSITION);
			// west/east flag (1 = east), polarisation, roll-off, modulation system (1 = DVB-S2)
			// and modulation type
			descriptor.push_back(static_cast<unsigned char>(
				0x80 |
				(DVBS2_POLARISATION_HORIZONTAL << 5) |
				(DVBS2_ROLL_OFF_035 << 3) |
				(1 << 2) |
				DVBS2_MODULATION_QPSK));
			put32(descriptor, (symbolRateBCD << 4) | DVBS2_FEC_3_4);
			return true;
		default:
			return false;
	}
}

/// Make a (long) section, with the CRC32 at the end
/// @param flags specifies the bits of the first byte of the section length (0xB0 for PAT, 0xF0 for SDT and NIT)
/// @param idExt specifies the table ID extension (transport stream ID for PAT and SDT, network ID for NIT)
Bytes makeSection(
		const int tableID,
		const unsigned int flags,
		const unsigned int idExt,
		const unsigned int version,
		const std::size_t sectionNr,
		const std::size_t lastSectionNr,
		const Bytes &payload) {
	// 5 = from table ID extension up to last section number   4 = CRC
	const std::size_t sectionLength = 5u + payload.size() + 4u;
	Bytes section;
	section.reserve(3u + sectionLength);
	section.push_back(static_cast<unsigned char>(tableID));
	section.push_back(static_cast<unsigned char>(flags | ((sectionLength >> 8) & 0x0F)));
	section.push_back(static_cast<unsigned char>(sectionLength & 0xFF));
	put16(section, idExt);
	section.push_back(static_cast<unsigned char>(0xC0 | ((version & 0x1F) << 1) | 0x01));
	section.push_back(static_cast<unsigned char>(sectionNr));
	section.push_back(static_cast<unsigned char>(lastSectionNr));
	section.insert(section.end(), payload.begin(), payload.end());
	put32(section, TableData::calculateCRC32(section.data(), section.size()));
	return section;
}

/// Put the section in TS packets and add those to 'out'
void appendPackets(TSData &out, const int pid, const Bytes &section, unsigned int &cc) {
	std::size_t offset = 0;
	bool first = true;
	while (offset < section.size()) {
		unsigned char packet[Generator::PACKET_SIZE];
		// Unused bytes are stuffing
		std::memset(packet, 0xFF, sizeof(packet));
		packet[0] = 0x47;
		packet[1] = static_cast<unsigned char>((first ? 0x40 : 0x00) | ((pid >> 8) & 0x1F));
		packet[2] = static_cast<unsigned char>(pid & 0xFF);
		packet[3] = static_cast<unsigned char>(0x10 | (cc & 0x0F));  // payload only
		cc = (cc + 1u) & 0x0F;
		std::size_t pos = 4;
		if (first) {
			packet[pos++] = 0x00;  // pointer field
			first = false;
		}
		const std::size_t size = std::min(Generator::PACKET_SIZE - pos, section.size() - offset);
		std::memcpy(&packet[pos], &section[offset], size);
		offset += size;
		out.append(packet, Generator::PACKET_SIZE);
	}
}

}

// =============================================================================
// -- Constructors and destructor ----------------------------------------------
// =============================================================================

Generator::Generator() :
		_built(false),
		_signature(0),
		_version(0) {
	_pat.pid = PAT_PID;
	_pat.interval = PAT_INTERVAL;
	_sdt.pid = SDT_PID;
	_sdt.interval = SDT_INTERVAL;
	_nit.pid = NIT_PID;
	_nit.interval = NIT_INTERVAL;
}

// =============================================================================
//  -- Other member functions --------------------------------------------------
// =============================================================================

void Generator::reset() {
	base::MutexLock lock(_mutex);
	_built = false;
	_pending.clear();
}

void Generator::buildSections(
		const FeID id,
		const base::M3UParser::TransformationMap &info,
		const DeliverySystem system,
		const uint32_t scanFreq) {
	// PAT: the only program is the NIT, this Transport Stream has no services
	{
		Bytes payload;
		put16(payload, 0x0000);                  // program number 0 is the NIT
		put16(payload, 0xE000 | NIT_PID);        // reserved bits and the PID of the NIT
		_pat.sections.clear();
		_pat.sections.push_back(makeSection(TableData::PAT_ID, 0xB0,
			SCAN_TRANSPORT_STREAM_ID, _version, 0, 0, payload));
	}
	// SDT: for this Transport Stream, there are no services
	{
		Bytes payload;
		put16(payload, ORIGINAL_NETWORK_ID);
		payload.push_back(0xFF);                 // reserved
		_sdt.sections.clear();
		_sdt.sections.push_back(makeSection(TableData::SDT_ID, 0xF0,
			SCAN_TRANSPORT_STREAM_ID, _version, 0, 0, payload));
	}
	// NIT: this Transport Stream and one for each frequency of the M3U file
	struct Entry {
		unsigned int transportStreamID;
		Bytes descriptor;
	};
	std::vector<Entry> entries;
	const auto addEntry = [&](const unsigned int tsID, const double freq) {
		Entry entry;
		entry.transportStreamID = tsID;
		if (makeDeliveryDescriptor(system, freq, entry.descriptor)) {
			entries.push_back(std::move(entry));
		} else {
			SI_LOG_INFO("Frontend: @#1, Generating NIT: frequency @#2 MHz can not be used for this delivery system, skipping",
				id, freq);
		}
	};
	unsigned int transportStreamID = SCAN_TRANSPORT_STREAM_ID;
	addEntry(transportStreamID, static_cast<double>(scanFreq));
	for (const auto &item : info) {
		++transportStreamID;
		addEntry(transportStreamID, item.second.freq);
	}

	Bytes networkDescriptors;
	networkDescriptors.push_back(0x40);  // network name descriptor
	networkDescriptors.push_back(static_cast<unsigned char>(NETWORK_NAME.size()));
	networkDescriptors.insert(networkDescriptors.end(), NETWORK_NAME.begin(), NETWORK_NAME.end());

	const std::size_t sectionCount = std::max<std::size_t>(1u,
		(entries.size() + MAX_TRANSPORT_STREAMS_PER_NIT_SECTION - 1u) / MAX_TRANSPORT_STREAMS_PER_NIT_SECTION);
	_nit.sections.clear();
	for (std::size_t section = 0; section < sectionCount; ++section) {
		Bytes loop;
		const std::size_t begin = section * MAX_TRANSPORT_STREAMS_PER_NIT_SECTION;
		const std::size_t end = std::min(entries.size(), begin + MAX_TRANSPORT_STREAMS_PER_NIT_SECTION);
		for (std::size_t i = begin; i < end; ++i) {
			put16(loop, entries[i].transportStreamID);
			put16(loop, ORIGINAL_NETWORK_ID);
			put16(loop, 0xF000u | static_cast<unsigned int>(entries[i].descriptor.size()));
			loop.insert(loop.end(), entries[i].descriptor.begin(), entries[i].descriptor.end());
		}
		Bytes payload;
		put16(payload, 0xF000u | static_cast<unsigned int>(networkDescriptors.size()));
		payload.insert(payload.end(), networkDescriptors.begin(), networkDescriptors.end());
		put16(payload, 0xF000u | static_cast<unsigned int>(loop.size()));
		payload.insert(payload.end(), loop.begin(), loop.end());
		_nit.sections.push_back(makeSection(TableData::NIT_ID, 0xF0,
			NETWORK_ID, _version, section, sectionCount - 1u, payload));
	}
	SI_LOG_INFO("Frontend: @#1, Generated PSI: version @#2, @#3 transport streams in the NIT (@#4 section(s))",
		id, _version, entries.size(), sectionCount);
}

void Generator::appendWhenDue(Table &table, const TimePoint now, TSData &out) {
	if (now < table.next) {
		return;
	}
	table.next = now + table.interval;
	for (const Bytes &section : table.sections) {
		appendPackets(out, table.pid, section, table.cc);
	}
}

TSData Generator::generatePSIFrom(
		const FeID id,
		const base::M3UParser::TransformationMap &info,
		const DeliverySystem system,
		const uint32_t scanFreq,
		const std::size_t maxSize) {
	base::MutexLock lock(_mutex);

	// Did something change that is used in the tables?
	std::size_t signature = std::hash<int>()(static_cast<int>(system));
	const auto combine = [&signature](const std::size_t hash) {
		signature ^= hash + 0x9E3779B9u + (signature << 6) + (signature >> 2);
	};
	combine(std::hash<uint32_t>()(scanFreq));
	for (const auto &item : info) {
		combine(std::hash<double>()(item.second.freq));
	}
	if (!_built || signature != _signature) {
		if (_built) {
			// New content, so a new version
			_version = (_version + 1u) & 0x1F;
		}
		_built = true;
		_signature = signature;
		buildSections(id, info, system, scanFreq);
		// Send all the tables directly
		_pat.next = TimePoint();
		_sdt.next = TimePoint();
		_nit.next = TimePoint();
	}

	const TimePoint now = std::chrono::steady_clock::now();
	appendWhenDue(_pat, now, _pending);
	appendWhenDue(_sdt, now, _pending);
	appendWhenDue(_nit, now, _pending);

	// Nobody is taking the packets, do not collect more and more
	if (_pending.size() > MAX_PENDING_PACKETS * PACKET_SIZE) {
		_pending.clear();
	}

	// Only complete packets and not more than there is room for
	const std::size_t size = std::min(_pending.size(), maxSize) / PACKET_SIZE * PACKET_SIZE;
	const TSData packets = _pending.substr(0, size);
	_pending.erase(0, size);
	return packets;
}

}
