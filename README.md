| Build Status | Coverity Scan | PayPal |
|-------|-------|-------|
| [![Build Status](https://travis-ci.org/Barracuda09/SATPI.svg)](https://travis-ci.org/Barracuda09/SATPI) | [![Coverity Scan](https://scan.coverity.com/projects/4842/badge.svg)](https://scan.coverity.com/projects/4842) | [![PayPal](https://img.shields.io/badge/donate-PayPal-blue.svg)](https://www.paypal.com/cgi-bin/webscr?cmd=_donations&business=H9AX9N7HWSWXE&item_name=SatPI&item_number=SatPI&currency_code=EUR&bn=PP%2dDonationsBF%3abtn_donateCC_LG%2egif%3aNonHosted) |

# SatPI

An SAT>IP server for linux, suitable for running on an Raspberry Pi, VU+, GigaBlue or any other linux box.

<a href="https://github.com/Barracuda09/SATPI/wiki/02.-Build-SatPI">See wiki on how to build SatPI</a>

Currently supporting:

- DVB-S(2), DVB-T(2) and DVB-C
- Web Interface for monitoring and configuring various things (http port 8875)
	- http://ip.of.your.box:8875
- Transform for example DVB-S(2) requests to DVB-C
- RTP/AVP and RTP/AVP/TCP streaming
- HTTP streaming
- Decrypting of channels via DVB-API protocol implemented by OSCam, therefore you need the dvbcsa library and an official subscription
- ICAM support needs an updated dvbcsa library
- Virtual tuners
  - FILE input, reading from an TS File
  - STREAMER input, reading from an multicast/unicast input
  - CHILDPIPE input, reading from an PIPE input for example wget and [childpipe-hdhomerun-example.sh](https://github.com/Barracuda09/SATPI/blob/master/scripts/childpipe-hdhomerun-example.sh) in combination with [mapping.m3u](https://github.com/Barracuda09/SATPI/blob/master/mapping.m3u)

**Security note:** SatPI is meant for a trusted home network. The web interface (HTTP),
RTSP and SSDP have no authentication, so do not expose these ports to the internet
(no port forwarding). Restrict them with a firewall to hosts that you trust.
See [SECURITY.md](SECURITY.md) for how to report a vulnerability.

To limit the risk:
- do not forward ports from the internet to the box, and use a firewall
- on a box with more than one network connection, bind SatPI to the local network
  with `--iface-name <interface>` (for example `eth0`). The name must be exact (see the
  names with `ip addr`), SatPI does not start when the interface is not found.
- in daemon mode, run it as a normal user with `--user <name>` instead of root. SatPI takes
  over the groups of that user, so for the DVB devices the user has to be in the group of
  `/dev/dvb` (often `video`). A normal user can not use port 554, so also set a higher port
  with `--rtsp-port`.

Stopping and restarting SatPI (the buttons on the Home page) is a `POST` with the header
`X-Requested-With: SatPI`, so a web page of another site can not do it. From a script:

	curl -X POST -H 'X-Requested-With: SatPI' http://ip.of.your.box:8875/STOP
	curl -X POST -H 'X-Requested-With: SatPI' http://ip.of.your.box:8875/RESTART

The same header is needed to change the settings (a `POST` of `SatPI.xml`, what the Configure
page does). The path of the Web-GUI and the path for the application data are not part of the
settings: set them with the options `--http-path` and `--app-data-path`. The web server only
serves files from the Web-GUI path.

-------
- The Description xml can be found like:
	- http://ip.of.your.box:8875/desc.xml

- The settings are in SatPI.xml and the Web interface uses this to build the content of the pages:
	- http://ip.of.your.box:8875/SatPI.xml

- The SatPI wiki can be found here:
	- https://github.com/Barracuda09/SATPI/wiki

Help
-------
Help in any way is appreciated, just send me an email with anything you can
contribute to the project, like:
- coding
- web design
- ideas / feature requests
- test reports
- spread the word!
- donate

Donate
------

If you like and use SatPI then please consider making a donation, to support my effort in
developing SatPI.<br>
Many thanks to all who donated already.<br>
<br>
Please find the Sponsor button here:
<a href="https://github.com/Barracuda09/SATPI"><img src="https://www.paypalobjects.com/en_US/NL/i/btn/btn_donateCC_LG.gif"/></a>

Contact
-------
If you like to contact me, you can do so by sending an email to:

    mpostema09 -at- gmail.com

Tested Programs
---------------
- Tvheadend: this is a TV streaming server see: https://tvheadend.org/
- DVBviewer Lite Edition. see http://www.satip.info/products
- Elgato Sat>IP App for Android
- VDR
- satip-client for Enigma2 boxes
- VLC <a href="http://satip.info/sites/satip/files/files/Microsoft%20Word%20-%20mini-howto_satip_with_vlc_v2.pdf">Howto</a>

Tested Hardware
---------------
- <a href="http://www.raspberrypi.org">Raspberry Pi</a>
- <a href="http://www.beagleboard.org">BeagleBone Black</a>
- <a href="http://www.orangepi.org">Orange Pi One with armbian</a>
- <a href="https://shop.sundtek.de">Sundtek DVB-C/T/T2</a>
- <a href="https://shop.sundtek.de">Sundtek SkyTV Ultimate Dual (2x DVB-S/S2/S2X)</a>
- <a href="http://www.satip.info/sites/satip/files/files/DSR41IP_GB.pdf">Schwaiger DSR41IP</a> - Thanks to Axel Hartmann for kindly suppling this to me
- DIGITALBOX IMPERIAL HD 6i - Thanks to <a href="https://www.apfutura.com">APfutura</a> for kindly suppling this to me
- Anysee-S2(LP) STV090x Multistandard
- HMP-Combo DVB-T2/C
- <a href="http://www.vuplus.de">VU+ Zero 4K with DVB-S2X Tuner</a>
- <a href="http://www.vuplus.de">VU+ Uno 4K with DVB-C FBC Tuner</a>
- <a href="https://gigablue.de/produkte">GigaBlue UHD Quad 4K with DVB-S2X FBC Tuner</a> - Thanks to <a href="https://store.impex-sat.de">Impex-Sat GmbH & Co. KG</a> for kindly suppling this to me
- <a href="https://gigablue.de/produkte">GigaBlue Ultra SCR-LNB / 24 SCR - 2 Legacy UHD 4K LNB</a> - Thanks to <a href="https://store.impex-sat.de">Impex-Sat GmbH & Co. KG</a> for kindly suppling this to me
- <a href="https://www.durasat.de/LNB/DUR-line/DUR-line-UK-124-Unicable-LNB.html">DUR-line UK 124 - Unicable LNB</a>

Build
-----
<a href="https://github.com/Barracuda09/SATPI/wiki/02.-Build-SatPI">See wiki on how to build SatPI</a>

- Always Update the Web folder as well, as it may contain new features

- To build SatPI just run these commands:

    `git clone https://github.com/Barracuda09/SATPI.git`<br/>
    `cd SATPI/`<br/>
    `make`<br/>

  This builds the newest changes (master). To build a release instead, before `make`:

    `git tag` -> see the releases<br/>
    `git checkout <release>` -> checkout (switch to) a release, for example V2.1.2<br/>
    `git branch` -> see on which branch you are working/building<br/>

- **Do not build or use a version older than 1.6.2.228** (V2.0.0 or newer), those have a
  security vulnerability: a path traversal in the web server, see
  [GHSA-fm9p-39p2-gf3c](https://github.com/Barracuda09/SATPI/security/advisories/GHSA-fm9p-39p2-gf3c).
  The version is shown on the Home page of the Web interface.

- See some new commits/changes you need, rebuild with:

    `cd SATPI`<br/>
    `git pull`<br/>
    `make`<br/>

- If you need to make a debug version to help with testing, use:

    `make debug`<br/>

- If you need to clean the project (because there was something wrong), use:

    `make clean`<br/>

- To look for memory errors, build with AddressSanitizer and UndefinedBehaviorSanitizer (on a
  PC, not for the box, it creates `satpi-asan`) and send malformed requests to it. This does
  everything: it builds, starts `satpi-asan` (with 2 simulated tuners, so it needs no hardware),
  runs the tests with malformed HTTP, RTSP, TS data and DVB-API messages, ends SatPI with a STOP
  and searches the logs for reports of the sanitizers and for threads that did not stop:

    `scripts/test-asan.sh --build`<br/>

  It ends with `RESULT: OK` or `RESULT: FAILED`, and shows the directory (below `/tmp`) with the
  logs. Without `--build` it uses the `satpi-asan` that is already built. Options that you add
  are passed to `scripts/test-malformed.py` as well, in addition to the standard ones (see the
  top of that script, for example `--seed N` to repeat a run). Use `--no-ts` or `--no-oscam`
  to leave out the malformed TS data or the fake OSCam server, `--with-settings` to also
  test the settings (wrong numbers in every number input), and `--with-ssdp` to also send
  malformed SSDP messages (multicast, sent from `127.0.0.1` so they stay on this machine;
  without this option nothing is sent to the network). To test a SatPI on a box, use
  `scripts/test-malformed.py` itself, with `--host`. The script shows the version of the SatPI
  that it tests. Never use it on a SatPI that you do not own.

- If you like to try OSCam with DVBAPI, use:

    `make debug LIBDVBCSA=yes`<br/>

- If you like to try OSCam with DVBAPI and ICAM, use:

    `make debug LIBDVBCSA=yes ICAM=yes`<br/>

- If you like to run it on an Enigma2 box **_(With the correct toolchain)_**, use:

    `make debug ENIGMA=yes`<br/>

- Here is an toolchain I use for Vu+ Receivers (Broadcom CPU) it has MIPS and ARM cross-compiler:

    `https://github.com/Broadcom/stbgcc-6.3/releases`<br/>

- If you see building errors, then perhaps your toolchain is not C++17 compatible. In this case try this before compiling:

    `make non-c++17`<br/>

- If you like to build the documentation, use:

    `make docu   (!! you need Doxygen and Graphviz/dot !!)`<br/>

Usage
-----
For help on options:

    ./satpi --help

For normal use just run:

    ./satpi   (!!Note you should have the appropriate privilege to open tcp/udp port 554!!)

Running as a normal user (example)
----------------------------------
By default SatPI runs as root. It is safer to run it as a normal user. This is an example for
a Vu+ (Enigma2, BusyBox) box, replace `satpi-user` and the paths with yours. It works in
daemon mode only (`--user` is ignored with `--no-daemon`).

1. Create the user and put it in the group of the DVB devices. The group is shown by
   `ls -l /dev/dvb/adapter0/` (usually `video`). BusyBox `addgroup` can not add a user to a
   group (older versions), but `sed` can add the name to the group line in `/etc/group`.
   When the group has no members yet (the line ends with a `:`), this does it:

       adduser satpi-user
       sed -i 's/^video:x:\([0-9]*\):$/video:x:\1:satpi-user/' /etc/group
       grep video /etc/group      (for example: video:x:44:satpi-user, the number can be different)
       id satpi-user              (must show the video group)

   When the group already has members, add `,satpi-user` to the end of the line.

2. SatPI writes its settings (SatPI.xml) in the app data path. Use a directory that the user
   owns on the internal flash of the box. A USB stick with FAT (vfat) can not be used for
   this: it has no owners (`chown` fails) and is only writable for root. Do not use `/var` or
   `/tmp` either, on many images those are lost at a reboot.

       mkdir -p /home/satpi-user/satpi-data
       cp /path/to/satpi/*.xml /home/satpi-user/satpi-data/     (your existing settings)
       chown -R satpi-user:satpi-user /home/satpi-user/satpi-data

   The program, `libdvbcsa.so.1` and the web directory only need to be readable.

3. Start it with a RTSP port above 1023 (a normal user can not use 554) and the interface
   to bind to:

       ./satpi --user satpi-user --iface-name eth0 --rtsp-port 8554 \
               --http-path /path/to/satpi/web --app-data-path /home/satpi-user/satpi-data

   Tvheadend gets the RTSP port from the `X-SATIP-RTSP-Port` header that SatPI sends with
   `desc.xml`. Not every SAT>IP client reads that header, some always use port 554 and will
   not find SatPI on another port. Other RTSP clients have to use
   `rtsp://ip.of.your.box:8554/`.

4. Check it:

       ps -o user,group,pid,cmd -C satpi
       grep -E 'Uid|Gid|Groups' /proc/$(pidof satpi)/status     (uid and gid of the user, the video group in Groups)
       netstat -ltnp | grep satpi                               (listens on the IP of eth0 only)

If a tuner does not open, check the rights of the devices in `/dev/dvb` and the log (Log page of
the Web interface).

Credit
-----
- Patches taken from fork maintained by [Logic Encoder](https://github.com/logicencoder/satpi)
