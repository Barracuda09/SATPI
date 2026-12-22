/* LogThrottle.h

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
#ifndef BASE_LOG_THROTTLE_H_INCLUDE
#define BASE_LOG_THROTTLE_H_INCLUDE BASE_LOG_THROTTLE_H_INCLUDE

#include <ctime>
#include <iterator>
#include <map>
#include <mutex>
#include <string>

namespace base {

/// Decides if a message that comes back all the time (for example a router that searches
/// for devices every minute) is written to the log. A message is logged when its key is
/// new, or when the last time is longer ago than the interval. The number of keys is
/// limited, so a network full of clients can not make this grow.
class LogThrottle {
	public:

		/// @param interval The seconds before the same message is logged again
		/// @param maxKeys The maximum number of keys that is remembered
		explicit LogThrottle(std::time_t interval = 600, std::size_t maxKeys = 256) :
			_interval(interval),
			_maxKeys(maxKeys) {}

		/// Is it time to log the message with this key? (Calling this counts as logging it.)
		bool allow(const std::string &key) {
			const std::time_t now = std::time(nullptr);
			std::lock_guard<std::mutex> lock(_mutex);
			const auto it = _last.find(key);
			if (it != _last.end()) {
				if (now - it->second < _interval) {
					return false;
				}
				it->second = now;
				return true;
			}
			if (_last.size() >= _maxKeys) {
				// Forget the keys that are expired, and all when there are still too many
				for (auto i = _last.begin(); i != _last.end(); ) {
					i = (now - i->second >= _interval) ? _last.erase(i) : std::next(i);
				}
				if (_last.size() >= _maxKeys) {
					_last.clear();
				}
			}
			_last[key] = now;
			return true;
		}

	private:
		const std::time_t _interval;
		const std::size_t _maxKeys;
		std::mutex _mutex;
		std::map<std::string, std::time_t> _last;
};

}

#endif // BASE_LOG_THROTTLE_H_INCLUDE
