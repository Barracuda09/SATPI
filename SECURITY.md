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
