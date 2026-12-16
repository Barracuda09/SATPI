/* DiSEqc.cpp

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
#include <input/dvb/delivery/DiSEqc.h>

#include <Log.h>
#include <StringConverter.h>

#include <cmath>
#include <string>

#include <fcntl.h>
#include <sys/ioctl.h>

namespace input::dvb::delivery {

	// ===========================================================================
	//  -- base::XMLSupport ------------------------------------------------------
	// ===========================================================================

	void DiSEqc::doAddToXML(std::string &xml) const {
		ADD_XML_NUMBER_INPUT(xml, "diseqc_repeat", _diseqcRepeat, 0, 10);
		ADD_XML_NUMBER_INPUT(xml, "delayBeforeWrite", _delayBeforeWrite, 10, 200);
		ADD_XML_NUMBER_INPUT(xml, "delayAfterWrite", _delayAfterWrite, 15, 180);
		doNextAddToXML(xml);
	}

	void DiSEqc::doFromXML(const std::string &xml) {
		std::string element;
		// The same ranges as the Web-GUI. The delays are waited for (sleep) during tuning, so a
		// big value would block the tuner.
		int value = 0;
		if (findXMLElement(xml, "diseqc_repeat.value", element) && StringConverter::toInt(element, value, 0, 10)) {
			_diseqcRepeat = value;
		}
		if (findXMLElement(xml, "delayBeforeWrite.value", element) && StringConverter::toInt(element, value, 10, 200)) {
			_delayBeforeWrite = value;
		}
		if (findXMLElement(xml, "delayAfterWrite.value", element) && StringConverter::toInt(element, value, 15, 180)) {
			_delayAfterWrite = value;
		}
		doNextFromXML(xml);
	}

	// ===========================================================================
	//  -- Other member functions ------------------------------------------------
	// ===========================================================================

	void DiSEqc::turnOffLNBPower(const int feFD, const FeID id) const {
		if (::ioctl(feFD, FE_SET_VOLTAGE, SEC_VOLTAGE_OFF) == -1) {
			SI_LOG_PERROR("Frontend: @#1, FE_SET_VOLTAGE failed to switch off", id);
		}
	}

	void DiSEqc::enableHigherLnbVoltage(const int feFD, const FeID id, const bool higherVoltage) const {
		if (::ioctl(feFD, FE_ENABLE_HIGH_LNB_VOLTAGE, higherVoltage ? 1 : 0) == -1) {
			SI_LOG_PERROR("Frontend: @#1, FE_ENABLE_HIGH_LNB_VOLTAGE failed to switch off", id);
		}
	}

	void DiSEqc::sendDiseqcResetCommand(const int feFD, const FeID id) {
		dvb_diseqc_master_cmd cmd = {{0xe0, 0x00, 0x00}, 3};

		SI_LOG_INFO("Frontend: @#1, Sending DiSEqC: [@#2] [@#3] [@#4] - DiSEqC 'Reset'",
			id, HEX(cmd.msg[0], 2), HEX(cmd.msg[1], 2), HEX(cmd.msg[2], 2));

		sendDiseqcMasterCommand(feFD, id, cmd, MiniDiSEqCSwitch::DoNotSend, 0);

		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}

	void DiSEqc::sendDiseqcPeripherialPowerOnCommand(const int feFD, const FeID id) {
		dvb_diseqc_master_cmd cmd = {{0xe0, 0x00, 0x03}, 3};

		SI_LOG_INFO("Frontend: @#1, Sending DiSEqC: [@#2] [@#3] [@#4] - DiSEqC 'Peripherial Power On'",
			id, HEX(cmd.msg[0], 2), HEX(cmd.msg[1], 2), HEX(cmd.msg[2], 2));

		sendDiseqcMasterCommand(feFD, id, cmd, MiniDiSEqCSwitch::DoNotSend, 0);

		std::this_thread::sleep_for(std::chrono::milliseconds(250));
	}

	bool DiSEqc::sendDiseqcMasterCommand(const int feFD, const FeID id, dvb_diseqc_master_cmd &cmd,
			const MiniDiSEqCSwitch sw, unsigned int repeatCmd,
			const fe_sec_voltage_t targetVoltage, const bool hiband) {
		// PATCH 3: DiSEqC sequence now:
		// 1. Turn OFF 22kHz tone (mandatory before DiSEqC)
		// 2. Set target LNB voltage (13V for V, 18V for H) - NOT always 18V
		// 3. Send DiSEqC command
		// 4. Send mini-DiSEqC burst (if configured)
		// 5. Set 22kHz tone based on hiband (ON for high band, OFF for low band)
		while (1) {
			if (::ioctl(feFD, FE_SET_TONE, SEC_TONE_OFF) == -1) {
				SI_LOG_PERROR("Frontend: @#1, FE_SET_TONE failed", id);
				return false;
			}
			if (::ioctl(feFD, FE_SET_VOLTAGE, targetVoltage) == -1) {
				SI_LOG_PERROR("Frontend: @#1, FE_SET_VOLTAGE failed", id);
				return false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(_delayBeforeWrite));
			if (::ioctl(feFD, FE_DISEQC_SEND_MASTER_CMD, &cmd) == -1) {
				SI_LOG_PERROR("Frontend: @#1, FE_DISEQC_SEND_MASTER_CMD failed", id);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(_delayAfterWrite));
			if (sw != MiniDiSEqCSwitch::DoNotSend) {
				fe_sec_mini_cmd_t sasbBurst = (sw == MiniDiSEqCSwitch::MiniA) ? SEC_MINI_A : SEC_MINI_B;
				if (::ioctl(feFD, FE_DISEQC_SEND_BURST, sasbBurst) == -1) {
					SI_LOG_PERROR("Frontend: @#1, FE_DISEQC_SEND_BURST failed", id);
					return false;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}

			// Set 22kHz tone based on hiband
			const auto tone = hiband ? SEC_TONE_ON : SEC_TONE_OFF;
			if (::ioctl(feFD, FE_SET_TONE, tone) == -1) {
				SI_LOG_PERROR("Frontend: @#1, FE_SET_TONE failed after DiSEqC", id);
			}

			// Should we repeat message
			if (repeatCmd > 0) {
				--repeatCmd;
				SI_LOG_INFO("Frontend: @#1, Sending DiSEqC: Command Repeated", id);
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
				// Framing 0xe1: Command from master, no reply required, repeated transmission
				cmd.msg[0] = 0xe1;
			} else {
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
				break;
			}
		}
		return true;
	}

}
