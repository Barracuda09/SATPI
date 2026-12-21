/* main.cpp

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

#include <Satpi.h>
#include <InterfaceAttr.h>
#include <StringConverter.h>
#include <Utils.h>
#include <base/ChildPIPEReader.h>

#include <atomic>
#include <iostream>
#include <fstream>
#include <algorithm>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <unistd.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <execinfo.h>

#define LOCK_FILE   "SatPI.lock"

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

namespace {
	std::atomic_bool exitApp;
	std::atomic_bool restartApp;
	int retval;
	int otherSig;
	std::string appName;

	void child_handler(int signum) {
		switch(signum) {
			case SIGCHLD:
			// fall-through
			case SIGINT:
			// fall-through
			case SIGALRM:
				retval = EXIT_FAILURE;
				exitApp = true;
				break;
			case SIGKILL:
				SI_LOG_INFO("stopping (KILL)");
			// fall-through
			case SIGUSR1:
			// fall-through
			case SIGHUP:
			// fall-through
			case SIGTERM:
				retval = EXIT_SUCCESS;
				exitApp = true;
				break;
			case SIGSEGV:
				Utils::createBackTrace(appName.data());
				exit(1);
				break;
			default:
				SI_LOG_ERROR("Handle 'Other' signal");
				otherSig = 1;
				break;
		}
	}

	void daemonize(const std::string &lockfile, const char *user) {
		pid_t pid, sid;
		int lfp = -1;
		char str[10];

		// already a daemon
		if ( getppid() == 1 ) {
			return;
		}

		// create the lock file as the current user
		// give group 'rw' permission and other users 'r' permissions
		if (!lockfile.empty()) {
			lfp = open(lockfile.data(), O_RDWR | O_CREAT, 0664);
			if (lfp < 0) {
				printf("unable to create lock file %s, %s (code=%d)\r\n", lockfile.data(), strerror(errno), errno);
				exit(EXIT_FAILURE);
			}
		}
		// drop current user, and try to run as 'user'
		if (user) {
			printf("try running as user: %s\r\n", user);
			struct passwd *pw = getpwnam(user);
			if (pw) {
				// When we are root, also take over the groups of 'user' (like 'video' for the DVB
				// devices) and leave the groups of root. This has to be done before 'setuid', after
				// that we are not allowed to anymore.
				const bool privileged = (geteuid() == 0);
				if (privileged) {
					if (initgroups(pw->pw_name, pw->pw_gid) != 0) {
						printf("unable to set the groups of user %s (%s)\r\n", user, strerror(errno));
						CLOSE_FD(lfp);
						exit(EXIT_FAILURE);
					}
					if (setgid(pw->pw_gid) != 0) {
						printf("unable to set gid: %d (%s)\r\n", pw->pw_gid, strerror(errno));
						CLOSE_FD(lfp);
						exit(EXIT_FAILURE);
					}
				}
				if (setuid(pw->pw_uid) != 0) {
					printf("unable to set uid: %d (%s)\r\n", pw->pw_uid, strerror(errno));
					CLOSE_FD(lfp);
					exit(EXIT_FAILURE);
				}
				// Make sure we can not become root again
				if (privileged && pw->pw_uid != 0 && setuid(0) == 0) {
					printf("still able to become root, stopping\r\n");
					CLOSE_FD(lfp);
					exit(EXIT_FAILURE);
				}
			} else {
				printf("unable to find user: %s\r\n", user);
				CLOSE_FD(lfp);
				exit(EXIT_FAILURE);
			}
		}

		// trap signals that we expect to receive
		signal(SIGCHLD, child_handler);
		signal(SIGUSR1, child_handler);
		signal(SIGALRM, child_handler);
		signal(SIGTERM, child_handler);
		signal(SIGHUP,  child_handler);
		signal(SIGKILL, child_handler);
		signal(SIGINT,  child_handler);
		signal(SIGSEGV, child_handler);
		// Clients can close the TCP connection while we are writing stream
		// data; without ignoring SIGPIPE the daemon dies with 'Broken pipe'.
		signal(SIGPIPE, SIG_IGN);

		// fork off the parent process
		pid = fork();
		if (pid < 0) {
			printf("unable to fork daemon, %s (code=%d)\r\n", strerror(errno), errno);
			CLOSE_FD(lfp);
			exit(EXIT_FAILURE);
		}

		// if we got a good PID, then we can exit the parent process
		if (pid > 0) {
			// Wait for confirmation from the child via SIGUSR1, or
			// for two seconds to elapse (SIGALRM)
			CLOSE_FD(lfp);
			alarm(2);
			pause();
			exit(EXIT_FAILURE);
		}

		// Change the file mode mask
		umask(0);

		// at this point we are executing as the child process
		struct passwd *pw = getpwuid(geteuid());
		printf("running as user: %s with pid %d (%s)\r\n", pw->pw_name, getpid(), lockfile.data());

		// now record our pid to lockfile
		sprintf(str, "%d\n", getpid());
		if (write(lfp, str, strlen(str)) == -1) {
			printf("pid file write, %s (code=%d)\r\n", strerror(errno), errno);
		}
		CLOSE_FD(lfp);

		// cancel certain signals
		signal(SIGCHLD, SIG_DFL); // A child process dies
		signal(SIGTSTP, SIG_IGN); // Various TTY signals
		signal(SIGTTOU, SIG_IGN);
		signal(SIGTTIN, SIG_IGN);

		// create a new SID for the child process
		sid = setsid();
		if (sid < 0) {
			printf("unable to create a new session, %s (code %d)", strerror(errno), errno);
			exit(EXIT_FAILURE);
		}

		// redirect standard files to /dev/null
		if (!freopen("/dev/null", "r", stdin) ||
				!freopen("/dev/null", "w", stdout) ||
				!freopen("/dev/null", "w", stderr)) {
			printf("freopen failed, %s (code %d)", strerror(errno), errno);
			exit(EXIT_FAILURE);
		}

		// tell the parent process that we are running
		kill(getppid(), SIGUSR1);
	}

	void printUsage(const char *prog_name) {
		printf("Usage %s [OPTION]\r\n\r\nOptions:\r\n" \
			"\t--help                        show this help and exit\r\n" \
			"\t--version                     show the version number\r\n" \
			"\t--user xx                     run as user\r\n" \
			"\t--dvb-path <path>             set path were to find dvb devices default /dev/dvb\r\n" \
			"\t--app-data-path <path>        set path for application state data eg. xml files etc\r\n" \
			"\t--iface-name                  set the network interface to bind to (eg. eth0)\r\n" \
			"\t--http-path <path>            set root path of web/http pages\r\n" \
			"\t--http-port <port>            set http port default 8875 (1024 - 65535)\r\n" \
			"\t--rtsp-port <port>            set rtsp port default 554  ( 554 - 65535)\r\n" \
			"\t--backtrace <file>            backtrace 'file'\r\n" \
			"\t--ssdp-ttl <hops>             set the TTL that is used for SSDP server (1 - 15)\r\n" \
			"\t--childpipe <number>          enabled number amount of Frontends 'Child PIPE - TS Reader' (0 - 25)\r\n" \
			"\t--enable-unsecure-frontends   enable to use 'Child PIPE - TS Reader' in command directly\r\n" \
			"\t--no-daemon                   do NOT daemonize\r\n" \
			"\t--no-ssdp                     do NOT advertise server\r\n", prog_name);
	}

	// The number of a command line option. The whole text has to be a number between
	// 'min' and 'max', else false is returned and 'value' is not changed.
	bool optionNumber(const char *text, int &value, const int min, const int max) {
		const std::string number(text);
		if (number.find_first_not_of("0123456789") != std::string::npos) {
			return false;
		}
		return StringConverter::toInt(number, value, min, max);
	}

	void setupSignals() {
		signal(SIGSEGV, child_handler);
		signal(SIGKILL, child_handler);
		signal(SIGALRM, child_handler);
		signal(SIGPIPE, SIG_IGN);
	}
}

int main(int argc, char *argv[]) {
	bool daemon = true;
	char *user = nullptr;
	extern const char *satpi_version;
	exitApp = false;

	SatPI::Params params;

	//
	StringConverter::splitPath(argv[0], params.currentPath, appName);
	params.dvbPath = "/dev/dvb";
	try {
		// Check options
		for (int i = 1; i < argc; ++i) {
			if (strcmp(argv[i], "--no-ssdp") == 0) {
				params.ssdp = false;
			} else if (strcmp(argv[i], "--user") == 0) {
				if (i + 1 < argc) {
					++i;
					user = argv[i];
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--no-daemon") == 0) {
				daemon = false;
			} else if (strcmp(argv[i], "--dvb-path") == 0) {
				if (i + 1 < argc) {
					++i;
					params.dvbPath = argv[i];
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--childpipe") == 0) {
				if (i + 1 < argc) {
					++i;
					if (!optionNumber(argv[i], params.numberOfChildPIPE, 0, 25)) {
						printUsage(argv[0]);
						return EXIT_FAILURE;
					}
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--enable-unsecure-frontends") == 0) {
				params.enableUnsecureFrontends = true;
			} else if (strcmp(argv[i], "--app-data-path") == 0) {
				if (i + 1 < argc) {
					++i;
					params.appdataPath = argv[i];
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--iface-name") == 0) {
				if (i + 1 < argc) {
					++i;
					params.ifaceName = argv[i];
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--http-path") == 0) {
				if (i + 1 < argc) {
					++i;
					params.webPath = argv[i];
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--http-port") == 0) {
				if (i + 1 < argc) {
					++i;
					int port = 0;
					if (!optionNumber(argv[i], port, Properties::HTTP_PORT_MIN, Properties::TCP_PORT_MAX)) {
						printUsage(argv[0]);
						return EXIT_FAILURE;
					}
					params.httpPort = port;
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--rtsp-port") == 0) {
				if (i + 1 < argc) {
					++i;
					int port = 0;
					if (!optionNumber(argv[i], port, Properties::RTSP_PORT_MIN, Properties::TCP_PORT_MAX)) {
						printUsage(argv[0]);
						return EXIT_FAILURE;
					}
					params.rtspPort = port;
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--backtrace") == 0) {
				if (i + 1 < argc) {
					++i;
					Utils::annotateBackTrace(appName.data(), argv[i]);
					return EXIT_SUCCESS;
				}
				printUsage(argv[0]);
				return EXIT_FAILURE;
			} else if (strcmp(argv[i], "--ssdp-ttl") == 0) {
				if (i + 1 < argc) {
					++i;
					if (!optionNumber(argv[i], params.ssdpTTL, 1, 15)) {
						printUsage(argv[0]);
						return EXIT_FAILURE;
					}
				} else {
					printUsage(argv[0]);
					return EXIT_FAILURE;
				}
			} else if (strcmp(argv[i], "--version") == 0) {
				std::cout << "SatPI version: " << satpi_version << "\r\n";
				return EXIT_SUCCESS;
			} else if (strcmp(argv[i], "--help") == 0) {
				printUsage(argv[0]);
				return EXIT_SUCCESS;
			} else {
				printUsage(argv[0]);
				return EXIT_FAILURE;
			}
		}
	} catch (...) {
		printUsage(argv[0]);
		return EXIT_FAILURE;
	}

	// Open logging
	Log::openAppLog("SatPI", daemon);

	// A requested network interface must exist. When it is not found the servers would
	// listen on all interfaces (0.0.0.0) without telling, so stop here.
	if (!params.ifaceName.empty()) {
		const InterfaceAttr iface(params.ifaceName);
		if (!iface.isFound()) {
			printf("Unable to find the network interface '%s' (see the names with: ip addr)\r\n",
				params.ifaceName.data());
			return EXIT_FAILURE;
		}
	}

	// Daemonize
	if (daemon) {
		daemonize("/var/lock/" LOCK_FILE, user);
	}

	// trap signals that we expect to receive
	setupSignals();

	// notify we are alive
	SI_LOG_INFO("--- Starting SatPI version: @#1 ---", satpi_version);
	SI_LOG_INFO("Number of processors online: @#1", base::ThreadBase::getNumberOfProcessorsOnline());
	do {
		try {
			restartApp = false;

#ifdef ADDDVBCA
			DVBCA dvbca;
			dvbca.startThread();
#endif
			SatPI satpi(params);

			// Loop
			while (!exitApp && !restartApp) {
				std::this_thread::sleep_for(std::chrono::milliseconds(150));
				restartApp = satpi.restartApplication();
				// keep 'exitApp' when it is set by a signal
				exitApp = exitApp || satpi.exitApplication();
			}
		} catch (...) {
			SI_LOG_ERROR("Main: Caught an Exception");
		}
		if (restartApp) {
			SI_LOG_INFO("--- Restarting SatPI version: @#1 ---", satpi_version);
		}
	} while (restartApp);
	SI_LOG_INFO("--- stopped ---");

	Log::closeAppLog();

	return EXIT_SUCCESS;
}
