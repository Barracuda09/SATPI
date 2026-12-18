# Security Policy

## Supported Versions

Only the latest release is supported. Security fixes are made for the latest
release only, so please update to the newest version before reporting.

## Reporting a Vulnerability

Please report a vulnerability **privately**, do not open a public issue.

Use the **Report a vulnerability** button on the
[Security tab](../../security/advisories/new) of this repository. This opens a
private conversation with the maintainer.

Please include:
- the SatPI version (see the About/Home page or the first lines of the log)
- how you run SatPI (device, OS, how the ports are reachable)
- the steps to reproduce, for example the request that you send
- what you think the impact is

You can expect an answer within a reasonable time. SatPI is maintained in free
time, so this can take a while. A fix is released together with a GitHub
security advisory, and you will be credited if you want to be named.

## Scope and Hardening

SatPI is meant for use in a trusted home network:
- The web interface (HTTP), RTSP and SSDP have no authentication.
- Do not expose the HTTP or RTSP port to the internet. Restrict them with a
  firewall to hosts that you trust.
- SatPI often runs with high privileges on a set-top box, so treat every
  device that can reach its ports as trusted.

## Known Limitations

These follow from the design of SAT>IP or from options that you choose. They are known,
and are not treated as vulnerabilities:

- There is no authentication and no encryption. Every host that can reach the HTTP port can
  also use the Web interface: change the settings, stop and restart SatPI, and read the log.
  The header `X-Requested-With: SatPI` that these requests need protects against a web page
  of another site, not against a host in your network.
- The settings of the OSCam connection (the address and port of the server) can be changed in
  the same way. SatPI then connects to that server and trusts it for the keys that it sends.
  The messages are checked (length, adapter and parity), but a server that you do not control
  can still send wrong keys.
- The virtual STREAMER input is always available: a client can let SatPI read a multicast
  group of your network, and the tables in that data are parsed.
- With `--enable-unsecure-frontends` a client can let SatPI run a command (CHILDPIPE) or read a
  file (FILE). Never use it in a network that you do not trust completely.
- The Web interface and the log show information about your system: the addresses of the
  clients, the channels that they watch, the paths of the directories, and the complete
  command of a CHILDPIPE (`exec=`). Do not put a password in `mapping.m3u`.
- The build option `DVBCA=yes` (CAM support) is experimental. It uses the fixed path
  `/tmp/fifo`, and reads the data of the CA device without all the checks. Do not use it on a
  system with other users.
- After a crash, a back trace is written to the fixed path `/tmp/satpi.bt`.

## Testing

Before a release, SatPI is tested with a build with AddressSanitizer and
UndefinedBehaviorSanitizer (`make asan LIBDVBCSA=yes SIMU=yes`) and the script
`scripts/test-malformed.py`, that sends malformed requests, messages and settings (and with
`--ts` malformed TS data, and with `--oscam` malformed DVB-API messages of a fake OSCam
server). The script `scripts/test-asan.sh` does all of this in one run: it builds, starts
SatPI, runs the tests, ends SatPI with a STOP and searches the logs for reports of the
sanitizers, for a thread that did not stop in time and for an exception that was not handled.
A release is made only when it ends with `RESULT: OK`.

If you find a request that stops SatPI, or a report of the sanitizers, please report it as
described above.
