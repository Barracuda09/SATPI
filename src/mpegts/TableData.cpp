/* TableData.cpp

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
#include <mpegts/TableData.h>

#include <Log.h>

#include <array>

namespace mpegts {

namespace {
	std::array<uint32_t, 256> globalCRC32Table  {
		0x00000000, 0x04c11db7, 0x09823b6e, 0x0d4326d9,
		0x130476dc, 0x17c56b6b, 0x1a864db2, 0x1e475005,
		0x2608edb8, 0x22c9f00f, 0x2f8ad6d6, 0x2b4bcb61,
		0x350c9b64, 0x31cd86d3, 0x3c8ea00a, 0x384fbdbd,
		0x4c11db70, 0x48d0c6c7, 0x4593e01e, 0x4152fda9,
		0x5f15adac, 0x5bd4b01b, 0x569796c2, 0x52568b75,
		0x6a1936c8, 0x6ed82b7f, 0x639b0da6, 0x675a1011,
		0x791d4014, 0x7ddc5da3, 0x709f7b7a, 0x745e66cd,
		0x9823b6e0, 0x9ce2ab57, 0x91a18d8e, 0x95609039,
		0x8b27c03c, 0x8fe6dd8b, 0x82a5fb52, 0x8664e6e5,
		0xbe2b5b58, 0xbaea46ef, 0xb7a96036, 0xb3687d81,
		0xad2f2d84, 0xa9ee3033, 0xa4ad16ea, 0xa06c0b5d,
		0xd4326d90, 0xd0f37027, 0xddb056fe, 0xd9714b49,
		0xc7361b4c, 0xc3f706fb, 0xceb42022, 0xca753d95,
		0xf23a8028, 0xf6fb9d9f, 0xfbb8bb46, 0xff79a6f1,
		0xe13ef6f4, 0xe5ffeb43, 0xe8bccd9a, 0xec7dd02d,
		0x34867077, 0x30476dc0, 0x3d044b19, 0x39c556ae,
		0x278206ab, 0x23431b1c, 0x2e003dc5, 0x2ac12072,
		0x128e9dcf, 0x164f8078, 0x1b0ca6a1, 0x1fcdbb16,
		0x018aeb13, 0x054bf6a4, 0x0808d07d, 0x0cc9cdca,
		0x7897ab07, 0x7c56b6b0, 0x71159069, 0x75d48dde,
		0x6b93dddb, 0x6f52c06c, 0x6211e6b5, 0x66d0fb02,
		0x5e9f46bf, 0x5a5e5b08, 0x571d7dd1, 0x53dc6066,
		0x4d9b3063, 0x495a2dd4, 0x44190b0d, 0x40d816ba,
		0xaca5c697, 0xa864db20, 0xa527fdf9, 0xa1e6e04e,
		0xbfa1b04b, 0xbb60adfc, 0xb6238b25, 0xb2e29692,
		0x8aad2b2f, 0x8e6c3698, 0x832f1041, 0x87ee0df6,
		0x99a95df3, 0x9d684044, 0x902b669d, 0x94ea7b2a,
		0xe0b41de7, 0xe4750050, 0xe9362689, 0xedf73b3e,
		0xf3b06b3b, 0xf771768c, 0xfa325055, 0xfef34de2,
		0xc6bcf05f, 0xc27dede8, 0xcf3ecb31, 0xcbffd686,
		0xd5b88683, 0xd1799b34, 0xdc3abded, 0xd8fba05a,
		0x690ce0ee, 0x6dcdfd59, 0x608edb80, 0x644fc637,
		0x7a089632, 0x7ec98b85, 0x738aad5c, 0x774bb0eb,
		0x4f040d56, 0x4bc510e1, 0x46863638, 0x42472b8f,
		0x5c007b8a, 0x58c1663d, 0x558240e4, 0x51435d53,
		0x251d3b9e, 0x21dc2629, 0x2c9f00f0, 0x285e1d47,
		0x36194d42, 0x32d850f5, 0x3f9b762c, 0x3b5a6b9b,
		0x0315d626, 0x07d4cb91, 0x0a97ed48, 0x0e56f0ff,
		0x1011a0fa, 0x14d0bd4d, 0x19939b94, 0x1d528623,
		0xf12f560e, 0xf5ee4bb9, 0xf8ad6d60, 0xfc6c70d7,
		0xe22b20d2, 0xe6ea3d65, 0xeba91bbc, 0xef68060b,
		0xd727bbb6, 0xd3e6a601, 0xdea580d8, 0xda649d6f,
		0xc423cd6a, 0xc0e2d0dd, 0xcda1f604, 0xc960ebb3,
		0xbd3e8d7e, 0xb9ff90c9, 0xb4bcb610, 0xb07daba7,
		0xae3afba2, 0xaafbe615, 0xa7b8c0cc, 0xa379dd7b,
		0x9b3660c6, 0x9ff77d71, 0x92b45ba8, 0x9675461f,
		0x8832161a, 0x8cf30bad, 0x81b02d74, 0x857130c3,
		0x5d8a9099, 0x594b8d2e, 0x5408abf7, 0x50c9b640,
		0x4e8ee645, 0x4a4ffbf2, 0x470cdd2b, 0x43cdc09c,
		0x7b827d21, 0x7f436096, 0x7200464f, 0x76c15bf8,
		0x68860bfd, 0x6c47164a, 0x61043093, 0x65c52d24,
		0x119b4be9, 0x155a565e, 0x18197087, 0x1cd86d30,
		0x029f3d35, 0x065e2082, 0x0b1d065b, 0x0fdc1bec,
		0x3793a651, 0x3352bbe6, 0x3e119d3f, 0x3ad08088,
		0x2497d08d, 0x2056cd3a, 0x2d15ebe3, 0x29d4f654,
		0xc5a92679, 0xc1683bce, 0xcc2b1d17, 0xc8ea00a0,
		0xd6ad50a5, 0xd26c4d12, 0xdf2f6bcb, 0xdbee767c,
		0xe3a1cbc1, 0xe760d676, 0xea23f0af, 0xeee2ed18,
		0xf0a5bd1d, 0xf464a0aa, 0xf9278673, 0xfde69bc4,
		0x89b8fd09, 0x8d79e0be, 0x803ac667, 0x84fbdbd0,
		0x9abc8bd5, 0x9e7d9662, 0x933eb0bb, 0x97ffad0c,
		0xafb010b1, 0xab710d06, 0xa6322bdf, 0xa2f33668,
		0xbcb4666d, 0xb8757bda, 0xb5365d03, 0xb1f740b4
	};

	/// The character tables that are supported for DVB text
	enum class TextTable {
		Latin1,      ///< Default table (used as ISO 8859-1)
		ISO8859_2,
		ISO8859_5,
		ISO8859_7,
		ISO8859_9,
		ISO8859_15,
		UTF8,
		UCS2,
		Unsupported  ///< Only the ASCII characters are kept
	};

	/// ISO 8859-2 (Latin-2) 0xA0 - 0xFF
	constexpr std::array<uint16_t, 96> ISO8859_2_TABLE {
		0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7,
		0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
		0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7,
		0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
		0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7,
		0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
		0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7,
		0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
		0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7,
		0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
		0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7,
		0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9
	};

	/// ISO 8859-7 (Greek) 0xA0 - 0xBF (0 = not defined), 0xC0 and up is linear
	constexpr std::array<uint16_t, 32> ISO8859_7_TABLE {
		0x00A0, 0x2018, 0x2019, 0x00A3, 0x20AC, 0x20AF, 0x00A6, 0x00A7,
		0x00A8, 0x00A9, 0x037A, 0x00AB, 0x00AC, 0x00AD, 0x0000, 0x2015,
		0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x0385, 0x0386, 0x00B7,
		0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F
	};

	/// Map a byte (0xA0 - 0xFF) of a single byte table to Unicode, 0 when there is no mapping
	uint32_t mapHighByte(const TextTable table, const unsigned char b) {
		switch (table) {
			case TextTable::Latin1:
				return b;
			case TextTable::ISO8859_2:
				return ISO8859_2_TABLE[b - 0xA0];
			case TextTable::ISO8859_5:
				if (b == 0xA0 || b == 0xAD) {
					return b;
				}
				if (b == 0xF0) {
					return 0x2116;
				}
				if (b == 0xFD) {
					return 0x00A7;
				}
				if (b <= 0xAC) {
					return 0x0401 + (b - 0xA1);
				}
				if (b <= 0xAF) {
					return 0x040E + (b - 0xAE);
				}
				if (b <= 0xEF) {
					return 0x0410 + (b - 0xB0);
				}
				if (b <= 0xFC) {
					return 0x0451 + (b - 0xF1);
				}
				return 0x045E + (b - 0xFE);
			case TextTable::ISO8859_7:
				if (b < 0xC0) {
					return ISO8859_7_TABLE[b - 0xA0];
				}
				if (b == 0xD2 || b == 0xFF) {
					return 0;
				}
				return 0x0390 + (b - 0xC0);
			case TextTable::ISO8859_9:
				switch (b) {
					case 0xD0: return 0x011E;
					case 0xDD: return 0x0130;
					case 0xDE: return 0x015E;
					case 0xF0: return 0x011F;
					case 0xFD: return 0x0131;
					case 0xFE: return 0x015F;
					default:   return b;
				}
			case TextTable::ISO8859_15:
				switch (b) {
					case 0xA4: return 0x20AC;
					case 0xA6: return 0x0160;
					case 0xA8: return 0x0161;
					case 0xB4: return 0x017D;
					case 0xB8: return 0x017E;
					case 0xBC: return 0x0152;
					case 0xBD: return 0x0153;
					case 0xBE: return 0x0178;
					default:   return b;
				}
			default:
				return 0;
		}
	}

	/// Append the code point as UTF-8
	void appendUTF8(std::string &str, const uint32_t cp) {
		if (cp < 0x80) {
			str.append(1, static_cast<char>(cp));
		} else if (cp < 0x800) {
			str.append(1, static_cast<char>(0xC0 | (cp >> 6)));
			str.append(1, static_cast<char>(0x80 | (cp & 0x3F)));
		} else if (cp < 0x10000) {
			str.append(1, static_cast<char>(0xE0 | (cp >> 12)));
			str.append(1, static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			str.append(1, static_cast<char>(0x80 | (cp & 0x3F)));
		} else {
			str.append(1, static_cast<char>(0xF0 | (cp >> 18)));
			str.append(1, static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
			str.append(1, static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			str.append(1, static_cast<char>(0x80 | (cp & 0x3F)));
		}
	}

	/// Append a character, control codes and characters that are not allowed are removed
	void appendChar(std::string &str, const uint32_t cp) {
		if (cp == 0x8A || cp == 0xE08A) {
			// DVB control code for a line break
			str.append(1, ' ');
		} else if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || (cp >= 0xE080 && cp <= 0xE09F) ||
				(cp >= 0xD800 && cp <= 0xDFFF) || cp == 0xFFFE || cp == 0xFFFF || cp > 0x10FFFF) {
			// Control codes (like the NUL at the end of a text) are not for us
		} else {
			appendUTF8(str, cp);
		}
	}
}

// =============================================================================
//  -- Static member functions -------------------------------------------------
// =============================================================================

uint32_t TableData::calculateCRC32(const unsigned char* data, const std::size_t len) noexcept {
	uint32_t crc = 0xffffffff;
	for(size_t i = 0; i < len; ++i) {
		crc = (crc << 8) ^ globalCRC32Table[((crc >> 24) ^ (data[i] & 0xff)) & 0xff];
	}
	return crc;
}

void TableData::copyToUTF8(std::string &str, const unsigned char* ptr, const std::size_t len) {
	if (ptr == nullptr || len == 0) {
		return;
	}
	// The first byte(s) can select the character table
	TextTable table = TextTable::Latin1;
	std::size_t i = 0;
	if (ptr[0] < 0x20) {
		i = 1;
		switch (ptr[0]) {
			case 0x01:
				table = TextTable::ISO8859_5;
				break;
			case 0x03:
				table = TextTable::ISO8859_7;
				break;
			case 0x05:
				table = TextTable::ISO8859_9;
				break;
			case 0x0B:
				table = TextTable::ISO8859_15;
				break;
			case 0x10:
				// Followed by two bytes: 0x00 and the number of the ISO 8859 part
				i = 3;
				table = TextTable::Unsupported;
				if (len >= 3 && ptr[1] == 0x00) {
					switch (ptr[2]) {
						case 1:  table = TextTable::Latin1;     break;
						case 2:  table = TextTable::ISO8859_2;  break;
						case 5:  table = TextTable::ISO8859_5;  break;
						case 7:  table = TextTable::ISO8859_7;  break;
						case 9:  table = TextTable::ISO8859_9;  break;
						case 15: table = TextTable::ISO8859_15; break;
						default: break;
					}
				}
				break;
			case 0x11:
				table = TextTable::UCS2;
				break;
			case 0x15:
				table = TextTable::UTF8;
				break;
			case 0x1F:
				// Followed by one byte: encoding_type_id
				i = 2;
				table = TextTable::Unsupported;
				break;
			default:
				// Not supported (or reserved) table
				table = TextTable::Unsupported;
				break;
		}
	}

	if (table == TextTable::UCS2) {
		for (; i + 1 < len; i += 2) {
			appendChar(str, (static_cast<uint32_t>(ptr[i]) << 8) | ptr[i + 1]);
		}
	} else if (table == TextTable::UTF8) {
		while (i < len) {
			const unsigned char b = ptr[i];
			if (b < 0x80) {
				appendChar(str, b);
				++i;
				continue;
			}
			std::size_t extra = 0;
			uint32_t cp = 0;
			if (b >= 0xC2 && b <= 0xDF) {
				extra = 1;
				cp = b & 0x1F;
			} else if (b >= 0xE0 && b <= 0xEF) {
				extra = 2;
				cp = b & 0x0F;
			} else if (b >= 0xF0 && b <= 0xF4) {
				extra = 3;
				cp = b & 0x07;
			} else {
				// Invalid byte
				++i;
				continue;
			}
			if (i + extra >= len) {
				// Incomplete sequence at the end
				break;
			}
			bool valid = true;
			for (std::size_t k = 1; k <= extra; ++k) {
				if ((ptr[i + k] & 0xC0) != 0x80) {
					valid = false;
					break;
				}
				cp = (cp << 6) | (ptr[i + k] & 0x3F);
			}
			if (!valid) {
				++i;
				continue;
			}
			// Skip overlong sequences, appendChar skips the other not allowed characters
			if ((extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000)) {
				i += extra + 1;
				continue;
			}
			appendChar(str, cp);
			i += extra + 1;
		}
	} else {
		// Single byte tables
		for (; i < len; ++i) {
			const unsigned char b = ptr[i];
			if (b < 0xA0) {
				// ASCII and the control codes, appendChar handles those
				appendChar(str, b);
			} else if (const uint32_t cp = mapHighByte(table, b); cp != 0) {
				appendChar(str, cp);
			}
		}
	}
}

// =============================================================================
//  -- Other member functions --------------------------------------------------
// =============================================================================

void TableData::clear() noexcept {
	_numberOfSections = 0;
	_currentSectionNumber = 0;
	_collectingFinished = false;
	_dataTable.clear();
}

const char* TableData::getTableTXT(const int tableID) const noexcept {
	switch (tableID) {
		case PAT_ID:
			return "PAT";
		case CAT_ID:
			return "CAT";
		case PMT_ID:
			return "PMT";
		case NIT_ID:
		case NIT_OTHER_ID:
			return "NIT";
		case SDT_ID:
			return "SDT";
		case EIT1_ID:
			// Fall Through
		case EIT2_ID:
			return "EIT";
		case ECM0_ID:
			// Fall Through
		case ECM1_ID:
			return "ECM";
		case EMM1_ID:
			// Fall Through
		case EMM2_ID:
			// Fall Through
		case EMM3_ID:
			return "EMM";
		default:
			return "Unknown Table ID";
	}
}

void TableData::collectData(const FeID id, const int tableID,
		const unsigned char* data, const bool trace, const bool raw) {
	Data &currentTableData = _dataTable[_currentSectionNumber];
	const std::size_t tableSize = currentTableData.data.size();
	const bool payloadStart = (data[1] & 0x40) == 0x40;
	if (payloadStart && data[4] == 0x00 && data[5] == tableID && tableSize == 0) {
		const int pid                   = ((data[1] & 0x1F) << 8) | data[2];
		const int cc                    =   data[3] & 0x0F;
		const std::size_t sectionLength = ((data[6] & 0x0F) << 8) | data[7];
		const int         version       =  (data[10] & 0x1F) >> 1;
		const int         nextIndicator =   data[10] & 0x1;
		const std::size_t secNr         =   data[11];
		const std::size_t lastSecNr     =   data[12];

		if (raw || secNr == _currentSectionNumber) {
			if (raw) {
				_numberOfSections = 1u;
			} else {
				_numberOfSections = lastSecNr + 1u;
			}
			currentTableData.sectionLength = sectionLength;
			currentTableData.version       = version;
			currentTableData.nextIndicator = nextIndicator;
			currentTableData.secNr         = secNr;
			currentTableData.lastSecNr     = lastSecNr;

			// Add Table Data
			if (addData(tableID, data, 188, pid, cc)) {
				if (trace) {
					SI_LOG_INFO("Frontend: @#1, @#2 - PID @#3: sectionLength: @#4  tableDataSize: @#5  secNr: @#6  lastSecNr: @#7  currSecNr: @#8",
						id, getTableTXT(tableID), DIGIT(pid, 4), sectionLength, currentTableData.data.size(), secNr, lastSecNr, _currentSectionNumber);
				}
				// Check did we finish collecting Table Data
				if (sectionLength <= (188 - 4 - 4)) { // 4 = TS Header  4 = CRC
					if (raw) {
						setCollected();
					} else {
						const unsigned char* crcData = currentTableData.data.data();
						const uint32_t crc     = CRC(crcData, sectionLength);
						const uint32_t calccrc = calculateCRC32(&crcData[5], sectionLength - 4 + 3);
						if (calccrc == crc) {
							currentTableData.crc = crc;
							setCollected();
						} else {
							SI_LOG_ERROR("Frontend: @#1, @#2 - CRC Error! Calc CRC32: @#3 - TS CRC32: @#4  Retrying to collect data...",
								id, getTableTXT(tableID), HEX(calccrc, 4), HEX(crc, 4));
							_dataTable.erase(_dataTable.find(_currentSectionNumber));
						}
					}
				}
			} else {
				_dataTable.erase(_dataTable.find(_currentSectionNumber));
			}
		}
	} else if (tableSize > 0) {
		const std::size_t sectionLength = currentTableData.sectionLength;

		// Get current PID and next CC
		const int pid = ((data[1] & 0x1f) << 8) | data[2];
		const int cc  =   data[3] & 0x0f;

		// Add Table Data without TS Header
		if (addData(tableID, &data[4], 188 - 4, pid, cc)) { // 4 = TS Header
			const std::size_t tableDataSize = currentTableData.data.size();
			if (trace) {
				SI_LOG_INFO("Frontend: @#1, @#2 - PID @#3: sectionLength: @#4  tableDataSize: @#5  secNr: @#6  lastSecNr: @#7  currSecNr: @#8",
					id, getTableTXT(tableID), DIGIT(pid, 4), sectionLength, tableDataSize, currentTableData.secNr, currentTableData.lastSecNr, _currentSectionNumber);
			}
			// Check did we finish collecting Table Data
			if (sectionLength <= (tableDataSize - 9)) { // 9 = Untill Table Section Length
				const unsigned char* crcData = currentTableData.data.data();
				const uint32_t crc     = CRC(crcData, sectionLength);
				const uint32_t calccrc = calculateCRC32(&crcData[5], sectionLength - 4 + 3);
				if (calccrc == crc) {
					currentTableData.crc = crc;
					setCollected();
				} else {
					SI_LOG_ERROR("Frontend: @#1, @#2 - CRC Error! Calc CRC32: @#3 - TS CRC32: @#4  Retrying to collect data...",
						id, getTableTXT(tableID), HEX(calccrc, 4), HEX(crc, 4));
					_dataTable.erase(_dataTable.find(_currentSectionNumber));
				}
			}
		} else {
			SI_LOG_ERROR("Frontend: @#1, @#2 - PID @#3: Unable to add data! Retrying to collect data",
				id, getTableTXT(tableID), DIGIT(pid, 4));
			_dataTable.erase(_dataTable.find(_currentSectionNumber));
		}
	} else {
//			SI_LOG_ERROR("Frontend: @#1, @#2 - PID @#3: Unable to add data! Retrying to collect data", id, getTableTXT(0), DIGIT(pid, 4));
		_dataTable.erase(_dataTable.find(_currentSectionNumber));
	}
}

bool TableData::addData(const int tableID, const unsigned char* data,
		const int length, const int pid, const int cc) {
	Data &currentTableData = _dataTable[_currentSectionNumber];
	currentTableData.tableID = tableID;
	// Is this the first try or a follow-up then check cc
	if (currentTableData.data.size() == 0 ||
		(cc == (currentTableData.cc + 1) % 0x10 && pid == currentTableData.pid)) {
		currentTableData.data.append(data, length);
		currentTableData.cc   = cc;
		currentTableData.pid  = pid;
		return true;
	}
	return false;
}

bool TableData::getDataForSectionNumber(const size_t secNr, TableData::Data &data) const noexcept {
	auto s = _dataTable.find(secNr);
	if (s != _dataTable.end()) {
		data = s->second;
		return true;
	}
	return false;
}

TSData TableData::getData(const size_t secNr) const {
	TableData::Data tableData;
	if (getDataForSectionNumber(secNr, tableData)) {
		return tableData.data;
	}
	return TSData();
}

int TableData::getAssociatedPID() const {
	TableData::Data tableData;
	if (getDataForSectionNumber(0, tableData)) {
		return tableData.pid;
	}
	return -1;
}

bool TableData::checkAllCollected() const noexcept {
	for (std::size_t i = 0; i < _numberOfSections; ++i) {
		TableData::Data tableData;
		if (getDataForSectionNumber(i, tableData) && tableData.collected) {
			_collectingFinished = true;
		} else {
			_collectingFinished = false;
			break;
		}
	}
	return _collectingFinished;
}

void TableData::setCollected() noexcept {
	_dataTable[_currentSectionNumber].collected = true;
	// Do we need to read more sections, then increment
	if (_currentSectionNumber < (_numberOfSections - 1)) {
		++_currentSectionNumber;
	}
}

}
