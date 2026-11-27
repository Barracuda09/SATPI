/* Generator.h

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
#ifndef MPEGTS_GENERATOR_H_INCLUDE
#define MPEGTS_GENERATOR_H_INCLUDE MPEGTS_GENERATOR_H_INCLUDE

#include <Defs.h>
#include <base/M3UParser.h>
#include <base/Mutex.h>
#include <mpegts/TableData.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mpegts {

/// The class @c Generator will generate PSI metadata for a given TransformationMap.
/// It generates the tables of a 'virtual' Transport Stream that advertises the
/// frequencies of the TransformationMap, so a client can find them by scanning
/// the network:
/// - PAT: only the NIT (there are no services in this Transport Stream)
/// - SDT: for this Transport Stream, without services
/// - NIT: this Transport Stream and every frequency of the TransformationMap
///        as a transponder (with a delivery system descriptor)
/// When a client tunes to one of those frequencies, the Transport Stream (with its own
/// PAT, PMT and SDT) of the transformed request is used.
class Generator {
		// =========================================================================
		//  -- Defines -------------------------------------------------------------
		// =========================================================================
	public:

		/// The delivery system that is used for the transponders in the NIT
		enum class DeliverySystem {
			DVB_C,
			DVB_S2
		};

		static constexpr std::size_t PACKET_SIZE = 188;
		static constexpr int PAT_PID = 0x0000;
		static constexpr int NIT_PID = 0x0010;
		static constexpr int SDT_PID = 0x0011;

		// =========================================================================
		//  -- Constructors and destructor -----------------------------------------
		// =========================================================================
	public:

		Generator();

		virtual ~Generator() = default;

		// =========================================================================
		//  -- Other member functions ----------------------------------------------
		// =========================================================================
	public:

		/// Forget what is generated, the next call to generatePSIFrom will generate
		/// all the tables again. Use this when a new session starts.
		void reset();

		/// Get the TS packets of the tables that should be sent now. The tables
		/// are repeated with their own interval (PAT 100 ms, SDT 500 ms, NIT 1 s).
		/// This will (re)generate the tables when the TransformationMap is changed.
		/// @param id specifies the frontend ID
		/// @param info specifies the info for generating the PSI metadata
		/// @param system specifies the delivery system to use in the NIT
		/// @param scanFreq specifies the frequency (MHz) of this Transport Stream
		/// @param maxSize specifies the maximum number of bytes that is returned
		/// @return TS packets (always a multiple of 188 bytes) that fit in maxSize,
		/// the packets that did not fit are returned with the next call
		TSData generatePSIFrom(
				FeID id,
				const base::M3UParser::TransformationMap &info,
				DeliverySystem system,
				uint32_t scanFreq,
				std::size_t maxSize);

		// =========================================================================
		//  -- Other member functions (private) ------------------------------------
		// =========================================================================
	private:

		using TimePoint = std::chrono::steady_clock::time_point;
		using Bytes = std::vector<unsigned char>;

		/// A generated table that is repeated
		struct Table {
			int pid = 0;
			std::chrono::milliseconds interval{0};
			/// The time when this table should be sent again
			TimePoint next{};
			/// Continuity counter for the PID of this table
			unsigned int cc = 0;
			/// The sections of this table
			std::vector<Bytes> sections;
		};

		/// Generate the sections of all tables
		void buildSections(
				FeID id,
				const base::M3UParser::TransformationMap &info,
				DeliverySystem system,
				uint32_t scanFreq);

		/// Add the TS packets of the table to 'out' when it is time to send it
		static void appendWhenDue(Table &table, TimePoint now, TSData &out);

		// =========================================================================
		//  -- Data members --------------------------------------------------------
		// =========================================================================
	private:

		base::Mutex _mutex;

		bool _built;
		std::size_t _signature;
		unsigned int _version;
		Table _pat;
		Table _sdt;
		Table _nit;
		/// TS packets that are generated, but did not fit yet
		TSData _pending;
};

}

#endif // MPEGTS_GENERATOR_H_INCLUDE
