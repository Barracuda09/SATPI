/* PacketBuffer.cpp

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
#include <mpegts/PacketBuffer.h>

#include <Log.h>

#include <cassert>
#include <cstring>
#include <climits>

namespace mpegts {

static_assert(PacketBuffer::MTU_MAX_TS_PACKET_SIZE < PacketBuffer::MTU, "TS Packet size bigger then MTU");
static_assert(CHAR_BIT == 8, "Error CHAR_BIT != 8");

// =============================================================================
//  -- Other member functions --------------------------------------------------
// =============================================================================

void PacketBuffer::initialize(const uint32_t ssrc, const long timestamp) noexcept {
	// initialize RTP header
	_buffer[0]  = 0x80;                     // version: 2, padding: 0, extension: 0, CSRC: 0
	_buffer[1]  = 33;                       // marker: 0, payload type: 33 (MP2T)
	_buffer[2]  = (0 >> 8) & 0xff;          // sequence number
	_buffer[3]  = (0 >> 0) & 0xff;          // sequence number
	_buffer[4]  = (timestamp >> 24) & 0xff; // timestamp
	_buffer[5]  = (timestamp >> 16) & 0xff; // timestamp
	_buffer[6]  = (timestamp >>  8) & 0xff; // timestamp
	_buffer[7]  = (timestamp >>  0) & 0xff; // timestamp
	_buffer[8]  = (ssrc >> 24) & 0xff;      // synchronization source
	_buffer[9]  = (ssrc >> 16) & 0xff;      // synchronization source
	_buffer[10] = (ssrc >>  8) & 0xff;      // synchronization source
	_buffer[11] = (ssrc >>  0) & 0xff;      // synchronization source
}

bool PacketBuffer::trySyncing() noexcept {
	const std::size_t size = getCurrentBufferSize();
	if (size < (TS_PACKET_SIZE * 3)) {
		return false;
	}
	if (isSynced()) {
		return true;
	}
	// Only search in the data that is actually written (size >= 3 TS packets here),
	// so we never look at stale or uninitialized bytes behind the write index.
	const std::size_t searchEnd = _writeIndex - (TS_PACKET_SIZE * 2);
	for (std::size_t i = RTP_HEADER_LEN; i < searchEnd; ++i) {
		const unsigned char* cData = _buffer + i;
		if (cData[TS_PACKET_SIZE * 0] == 0x47 &&
			cData[TS_PACKET_SIZE * 1] == 0x47 &&
			cData[TS_PACKET_SIZE * 2] == 0x47) {
			// found sync, now move it to begin of buffer (only the written data)
			const std::size_t cpySize = _writeIndex - i;
			_writeIndex = _writeIndex - (i - RTP_HEADER_LEN);
			_processedIndex = _writeIndex;
			std::memmove(_buffer + RTP_HEADER_LEN, cData, cpySize);
			return true;
		}
	}
	// did not find a sync, so flush buffer
	reset();
	return false;
}

void PacketBuffer::markTSForPurging(std::size_t packetNumber) noexcept {
	if (packetNumber < NUMBER_OF_TS_PACKETS) {
		// Invalid TS packets are labeled 0xFF _after_ the first SYNC Byte.
		unsigned char *cData = getTSPacketPtr(packetNumber);
		cData[1] = 0xFF;
		++_purgePending;
	}
}

void PacketBuffer::purge() noexcept {
	if (_purgePending == 0) {
		return;
	}
	if (_purgePending >= NUMBER_OF_TS_PACKETS) {
		reset();
		return;
	}
	_purgePending = 0;
	const std::size_t bufSize = getCurrentBufferSize();
	if (bufSize == 0) {
		return;
	}
	// Compact the buffer in place: move all packets that are not marked for
	// purging forward. The source and destination can overlap, so use memmove.
	const std::size_t completed = bufSize / TS_PACKET_SIZE;
	unsigned char* dst = getTSReadBufferPtr();
	for (std::size_t i = 0; i < completed; ++i) {
		unsigned char* src = getTSPacketPtr(i);
		if (src[1] == 0xFF) {
			// Marked for purging
			continue;
		}
		if (src != dst) {
			std::memmove(dst, src, TS_PACKET_SIZE);
		}
		dst += TS_PACKET_SIZE;
	}
	// Keep a trailing incomplete TS packet (partial read), it is not filtered yet.
	const std::size_t partial = bufSize % TS_PACKET_SIZE;
	if (partial > 0) {
		unsigned char* src = getTSPacketPtr(completed);
		if (src != dst) {
			std::memmove(dst, src, partial);
		}
		dst += partial;
	}
	_writeIndex = static_cast<std::size_t>(dst - _buffer);
	_processedIndex = _writeIndex;
}

void PacketBuffer::tagRTPHeaderWith(
		const uint32_t ssrc, const uint16_t cseq, const long timestamp) noexcept {
	// update sequence number
	_buffer[2] = ((cseq >> 8) & 0xFF);
	_buffer[3] =  (cseq & 0xFF);

	// update timestamp
	_buffer[4] = (timestamp >> 24) & 0xFF;
	_buffer[5] = (timestamp >> 16) & 0xFF;
	_buffer[6] = (timestamp >>  8) & 0xFF;
	_buffer[7] = (timestamp >>  0) & 0xFF;

	// Update synchronization source
	_buffer[8]  = (ssrc >> 24) & 0xFF;
	_buffer[9]  = (ssrc >> 16) & 0xFF;
	_buffer[10] = (ssrc >>  8) & 0xFF;
	_buffer[11] = (ssrc >>  0) & 0xFF;
}

}
