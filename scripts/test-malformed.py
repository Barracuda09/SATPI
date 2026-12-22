#!/usr/bin/env python3
#
# test-malformed.py
#
# Sends malformed requests and messages to a running SatPI (HTTP, RTSP, SSDP and the settings)
# and checks after every test that SatPI still answers. Use it with a normal build, and above
# all with the sanitizer build ('make asan'): that one stops with a report as soon as it reads
# or writes outside of an array.
#
# Start SatPI in one terminal, for example (on a PC, there is no need for a tuner):
#
#   mkdir -p /tmp/satpi-data
#   ASAN_OPTIONS=allow_user_segv_handler=0 ./satpi-asan --http-path ./web \
#       --app-data-path /tmp/satpi-data --no-daemon --rtsp-port 8554
#
# and run this script in another:
#
#   python3 scripts/test-malformed.py --host 127.0.0.1 --http-port 8875 --rtsp-port 8554
#
# Options: --slow (also test a client that is too slow, takes 25 seconds), --iface IP (the
# address of the network card to send the SSDP messages and the TS data from), --no-ssdp,
# --no-settings, and --ts (also send malformed TS data: PAT, PMT, SDT, NIT, CAT and EIT tables,
# to the multicast group that a streamer session reads; --ts-count N datagrams, --seed N to
# repeat a run. The data that caused a stop is saved in ts-fuzz-<seed>.hex).
# With --oscam the script is a fake OSCam server: it sets the OSCam settings of SatPI to this
# machine (--oscam-ip, the address that SatPI can reach, --oscam-port) and sends malformed
# DVB-API messages. SatPI has to be built with LIBDVBCSA=yes. This replaces the OSCam server
# of SatPI for a moment, the settings are restored at the end.
# With --stop the script ends with a STOP (POST /STOP, like the Web-GUI) and waits until SatPI is
# gone. A sanitizer build then writes its final report (leaks), scripts/test-asan.sh uses this.
#
# Notes:
# - The tests use the virtual 'streamer' input (no tuner), some also a dvbc/dvbt/dvbs2 request.
#   On a box with tuners such a request occupies a tuner for a moment.
# - A request that starts a stream with the streamer is repeated when the answer is 503 (the
#   streamer is used by one client at a time, and is free about a second after it is gone), and
#   an RTSP session that is set up is ended with a TEARDOWN. So the tests reach the code that
#   they are for, and a run takes a few minutes.
# - The test of the settings posts the settings back with every number input set to a
#   wrong value, and restores the settings at the end.
# - Never use this on a SatPI that you do not own.

import argparse
import http.client
import random
import re
import socket
import struct
import sys
import threading
import time
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET

STREAMER = 'msys=streamer&uri=%22udp@239.1.1.1:5004%22'


def status(response):
	"""The status code of a HTTP or RTSP response (0 when there is none)"""
	parts = response.split(b' ', 2)
	return int(parts[1]) if len(parts) > 1 and parts[1].isdigit() else 0


def number_inputs(root):
	"""All number inputs of the settings: a list of (path, 'value' element, minimum, maximum)"""
	found = []

	def to_int(parent, tag):
		for child in parent:
			if child.tag == tag:
				try:
					return int(child.text)
				except (TypeError, ValueError):
					return None
		return None

	def walk(element, path):
		path = path + '/' + element.tag
		kind = [child for child in element if child.tag == 'inputtype']
		value = [child for child in element if child.tag == 'value']
		if kind and kind[0].text == 'number' and value:
			found.append((path, value[0], to_int(element, 'minvalue'), to_int(element, 'maxvalue')))
		for child in element:
			walk(child, path)

	walk(root, '')
	return found


def numbers(xml):
	return {path: element.text for path, element, _, _ in number_inputs(ET.fromstring(xml))}


def mutated(xml, make_value):
	"""The settings, with in every number input the value that make_value(minimum, maximum)
	gives (None: leave the value as it is)"""
	root = ET.fromstring(xml)
	for _, element, minimum, maximum in number_inputs(root):
		value = make_value(minimum, maximum)
		if value is not None:
			element.text = value
	return ET.tostring(root, encoding='unicode', short_empty_elements=False)


class Satpi:
	def __init__(self, host, http_port, rtsp_port, iface):
		self.host = host
		self.http_port = http_port
		self.rtsp_port = rtsp_port
		self.iface = iface
		self.error = ''
		# True when the last check got something else than a HTTP reply (SatPI is running then)
		self.garbage = False

	def url(self, path):
		return 'http://%s:%d%s' % (self.host, self.http_port, path)

	def fetch_settings(self):
		with urllib.request.urlopen(self.url('/SatPI.xml'), timeout=10) as response:
			return response.read().decode()

	def version(self):
		"""The version of SatPI (the same text as the Web-GUI shows), or '' when it is not known"""
		try:
			root = ET.fromstring(self.fetch_settings())
			element = root.find('appdata/appversion')
			if element is not None and element.text:
				return element.text.strip()
		except Exception:
			pass
		return ''

	def alive(self):
		self.garbage = False
		try:
			with urllib.request.urlopen(self.url('/SatPI.xml'), timeout=5) as response:
				return response.status == 200
		except http.client.BadStatusLine as exception:
			# SatPI did answer, but with data in front of the HTTP reply (for example the TS data
			# of a stream that went on to the next connection)
			self.garbage = True
			self.error = repr(exception)
			return False
		except Exception as exception:
			# Keep the reason, so it can be shown
			self.error = repr(exception)
			return False

	def tcp(self, port, data, wait=1.0):
		"""Send the bytes, return what comes back. It stops when the server closes the connection
		or after 'wait' seconds in total, also when the server keeps on sending (a stream)."""
		received = []
		size = 0
		deadline = time.time() + wait
		try:
			with socket.create_connection((self.host, port), timeout=5) as sock:
				sock.sendall(data)
				while size < 1000000:
					remaining = deadline - time.time()
					if remaining <= 0:
						break
					sock.settimeout(remaining)
					chunk = sock.recv(65536)
					if not chunk:
						break
					received.append(chunk)
					size += len(chunk)
		except (socket.timeout, ConnectionError):
			pass
		return b''.join(received)

	def get(self, path, extra=''):
		request = 'GET %s HTTP/1.1\r\nHost: x\r\n%s\r\n' % (path, extra)
		return self.tcp(self.http_port, request.encode('latin-1'))

	def rtsp(self, method, uri, headers):
		lines = ['%s %s RTSP/1.0' % (method, uri)] + headers
		return self.tcp(self.rtsp_port, ('\r\n'.join(lines) + '\r\n\r\n').encode('latin-1'))

	def stream_get(self, path, extra='', tries=4):
		"""A GET that starts a stream with the streamer. The streamer is used by one client at
		a time, and is free again about a second after that client is gone. So an answer 503 is
		repeated, else the request never reaches the code that is tested."""
		reply = b''
		for _ in range(tries):
			reply = self.get(path, extra)
			if status(reply) != 503:
				break
			time.sleep(1.5)
		return reply

	def rtsp_setup(self, uri, headers, tries=4):
		"""A SETUP (repeated on a 503, like stream_get), and a TEARDOWN when it worked. A session
		lasts 60 seconds (a multicast session even longer), so the next test would get a 503."""
		reply = b''
		for _ in range(tries):
			reply = self.rtsp('SETUP', uri, headers)
			if status(reply) != 503:
				break
			time.sleep(1.5)
		if status(reply) == 200:
			session = re.search(rb'Session:\s*(\d+)', reply)
			stream = re.search(rb'com\.ses\.streamID:\s*(\d+)', reply)
			if session:
				self.rtsp('TEARDOWN', 'rtsp://%s:%d/stream=%s' % (self.host, self.rtsp_port,
					stream.group(1).decode() if stream else '1'),
					['CSeq: 2', 'Session: ' + session.group(1).decode()])
				time.sleep(1.5)
		return reply

	def post(self, path, body, header=True):
		"""POST like the Web-GUI does, returns the status code"""
		headers = {'Content-Type': 'text/xml'}
		if header:
			headers['X-Requested-With'] = 'SatPI'
		request = urllib.request.Request(self.url(path), data=body.encode(), method='POST',
			headers=headers)
		try:
			with urllib.request.urlopen(request, timeout=10) as response:
				return response.status
		except urllib.error.HTTPError as error:
			return error.code
		except Exception:
			return 0

	def stop(self, wait=20):
		"""Stop SatPI (POST /STOP with the header) and wait until it does not answer anymore.
		Returns an error text, or '' when SatPI is gone."""
		code = self.post('/STOP', '')
		if code != 204:
			return 'the answer to the STOP was %d, expected 204' % code
		deadline = time.time() + wait
		while time.time() < deadline:
			time.sleep(0.5)
			try:
				socket.create_connection((self.host, self.http_port), timeout=1).close()
			except OSError:
				return ''
		return 'SatPI still answers %d seconds after the STOP' % wait

	def ssdp(self, message):
		sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
		sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
		if self.iface:
			sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(self.iface))
		sock.sendto(message if isinstance(message, bytes) else message.encode(),
			('239.255.255.250', 1900))
		sock.close()

	def uuid(self):
		"""The UUID of SatPI (the UDN in desc.xml), or '' when it is not known"""
		try:
			with urllib.request.urlopen(self.url('/desc.xml'), timeout=10) as response:
				found = re.search(r'<UDN>\s*uuid:([^<\s]+)\s*</UDN>', response.read().decode(), re.I)
				if found:
					return found.group(1)
		except Exception:
			pass
		return ''

	def ssdp_search(self, target, wait=2.0):
		"""Send a M-SEARCH for 'target' and return the replies: a list of dicts with the headers
		(the names in capitals). The replies are sent back to this socket (unicast)."""
		sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
		sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
		if self.iface:
			sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(self.iface))
		sock.bind((self.iface or '', 0))
		message = ('M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: "ssdp:discover"\r\n'
			'MX: 1\r\nST: %s\r\nUSER-AGENT: Linux/1.0 UPnP/1.1 test-malformed\r\n\r\n' % target)
		sock.sendto(message.encode(), ('239.255.255.250', 1900))
		replies = []
		deadline = time.time() + wait
		while True:
			remaining = deadline - time.time()
			if remaining <= 0:
				break
			sock.settimeout(remaining)
			try:
				data, _ = sock.recvfrom(65536)
			except socket.timeout:
				break
			headers = {}
			for line in data.decode('latin-1').split('\r\n')[1:]:
				if ':' in line:
					name, value = line.split(':', 1)
					headers[name.strip().upper()] = value.strip()
			replies.append(headers)
		sock.close()
		return replies


# --- Malformed TS data: PAT, PMT, SDT, NIT, CAT and EIT tables, over the streamer input

TS_GROUP = ('239.1.1.1', 5004)


def rnd_bytes(rng, count):
	return bytes(rng.getrandbits(8) for _ in range(count))


def crc32_mpeg(data):
	crc = 0xFFFFFFFF
	for byte in data:
		crc ^= byte << 24
		for _ in range(8):
			if crc & 0x80000000:
				crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF
			else:
				crc = (crc << 1) & 0xFFFFFFFF
	return crc


def make_section(table_id, id_ext, payload, flags=0xB0, number=0, last=0, version=1):
	"""A (long) section with the CRC32 at the end"""
	body = struct.pack('>HBBB', id_ext & 0xFFFF, 0xC1 | ((version & 0x1F) << 1), number, last) + payload
	length = len(body) + 4
	data = bytes([table_id, (flags | ((length >> 8) & 0x0F)) & 0xFF, length & 0xFF]) + body
	return data + struct.pack('>I', crc32_mpeg(data))


def make_packets(pid, data, counters, pointer=0):
	"""Put a section in TS packets (with the pointer field, and a continuity counter per PID)"""
	payload = bytes([pointer]) + b'\xff' * pointer + data
	packets = []
	for offset in range(0, len(payload), 184):
		chunk = payload[offset:offset + 184]
		cc = counters.get(pid, 0)
		counters[pid] = (cc + 1) & 0x0F
		start = 0x40 if offset == 0 else 0x00
		header = bytes([0x47, start | ((pid >> 8) & 0x1F), pid & 0xFF, 0x10 | cc])
		packets.append(header + chunk + b'\xff' * (184 - len(chunk)))
	return packets


def descriptor(tag, body):
	return bytes([tag, len(body) & 0xFF]) + body


def random_descriptors(rng, tags, maximum):
	return b''.join(descriptor(rng.choice(tags), rnd_bytes(rng, rng.randint(0, 12)))
		for _ in range(rng.randint(0, maximum)))


def good_pat(rng):
	payload = b''.join(struct.pack('>HH', rng.choice((0, 1, 2, rng.randrange(65536))),
		0xE000 | rng.choice((0x10, 0x100, rng.randrange(0x2000)))) for _ in range(rng.randint(0, 30)))
	return 0x0000, make_section(0x00, rng.randrange(65536), payload)


def good_pmt(rng):
	program_info = random_descriptors(rng, (0x09, 0x05, 0x0A, 0x6A), 4)
	payload = struct.pack('>HH', 0xE000 | rng.randrange(0x2000), 0xF000 | len(program_info)) + program_info
	for _ in range(rng.randint(0, 10)):
		es_info = random_descriptors(rng, (0x09, 0x0A, 0x6A, 0x59, 0x56), 3)
		payload += struct.pack('>BHH', rng.choice((0x01, 0x03, 0x06, 0x0F, 0x1B, 0x24)),
			0xE000 | rng.randrange(0x2000), 0xF000 | len(es_info)) + es_info
	pid = rng.choice((0x100, 0x101, rng.randrange(0x20, 0x2000)))
	return pid, make_section(0x02, rng.choice((1, 2, rng.randrange(65536))), payload)


def good_sdt(rng):
	payload = struct.pack('>HB', rng.randrange(65536), 0xFF)
	for _ in range(rng.randint(0, 8)):
		provider = rnd_bytes(rng, rng.randint(0, 20))
		name = rnd_bytes(rng, rng.randint(0, 20))
		service = descriptor(0x48, bytes([rng.choice((1, 2, 0x16, 0x19)), len(provider)]) + provider
			+ bytes([len(name)]) + name)
		payload += struct.pack('>HBH', rng.randrange(65536), 0xFC | rng.randint(0, 3),
			(rng.randint(0, 7) << 13) | (rng.randint(0, 1) << 12) | len(service)) + service
	return 0x11, make_section(rng.choice((0x42, 0x46)), rng.randrange(65536), payload, flags=0xF0)


def good_nit(rng):
	network = descriptor(0x40, rnd_bytes(rng, rng.randint(0, 20)))
	payload = struct.pack('>H', 0xF000 | len(network)) + network
	loop = b''
	for _ in range(rng.randint(0, 10)):
		body = descriptor(rng.choice((0x43, 0x44, 0x5A, 0x41, 0x40)),
			rnd_bytes(rng, rng.choice((0, 11, 11, rng.randint(0, 30)))))
		loop += struct.pack('>HHH', rng.randrange(65536), rng.randrange(65536), 0xF000 | len(body)) + body
	payload += struct.pack('>H', 0xF000 | len(loop)) + loop
	return 0x10, make_section(rng.choice((0x40, 0x41)), rng.randrange(65536), payload, flags=0xF0)


def good_cat(rng):
	payload = b''.join(descriptor(0x09, struct.pack('>HH', rng.randrange(65536),
		0xE000 | rng.randrange(0x2000)) + rnd_bytes(rng, rng.randint(0, 6))) for _ in range(rng.randint(0, 5)))
	return 0x0001, make_section(0x01, 0xFFFF, payload)


def good_eit(rng):
	payload = struct.pack('>HHBB', rng.randrange(65536), rng.randrange(65536), 0, 0x4E) \
		+ rnd_bytes(rng, rng.randint(0, 100))
	return 0x12, make_section(rng.choice((0x4E, 0x4F, 0x50)), rng.randrange(65536), payload, flags=0xF0)


GENERATORS = (good_pat, good_pmt, good_sdt, good_nit, good_cat, good_eit)


def mutate(rng, data):
	"""Damage a section: bits, extreme bytes, cut off, longer, a wrong section length or random bytes"""
	data = bytearray(data)
	kind = rng.randint(0, 5)
	if kind == 0:
		for _ in range(rng.randint(1, 8)):
			data[rng.randrange(len(data))] ^= 1 << rng.randrange(8)
	elif kind == 1:
		for _ in range(rng.randint(1, 6)):
			data[rng.randrange(len(data))] = rng.choice((0x00, 0x01, 0x7F, 0x80, 0xFF, 0xF0, 0x0F))
	elif kind == 2:
		data = data[:rng.randrange(1, len(data))]
	elif kind == 3:
		data += rnd_bytes(rng, rng.randint(1, 300))
	elif kind == 4:
		length = rng.choice((0, 1, 3, 4, 5, 0x03FF, 0x0400, 0x0FFF))
		data[1] = (data[1] & 0xF0) | (length >> 8)
		data[2] = length & 0xFF
	else:
		start = rng.randrange(len(data))
		count = rng.randint(1, 20)
		data[start:start + count] = rnd_bytes(rng, count)
	# Most of the time with a right CRC32, else a parser that checks it first would reject it
	if rng.random() < 0.7 and len(data) > 4:
		data = data[:-4] + struct.pack('>I', crc32_mpeg(bytes(data[:-4])))
	return bytes(data)


def ts_iteration(rng, counters):
	"""The TS packets of one table (or some packets of random bytes)"""
	if rng.random() < 0.1:
		return [bytes([rng.choice((0x47, 0x47, 0x00, 0xFF))]) + rnd_bytes(rng, 187)
			for _ in range(rng.randint(1, 7))]
	pid, data = rng.choice(GENERATORS)(rng)
	if rng.random() < 0.8:
		data = mutate(rng, data)
	packets = make_packets(pid, data, counters, rng.choice((0, 0, 0, 1, 183, 184, 255)))
	# A packet that is missing (a section that is not complete) or one that is twice
	if len(packets) > 1 and rng.random() < 0.3:
		del packets[rng.randrange(len(packets))]
	elif rng.random() < 0.1:
		packets.append(packets[-1])
	# Now and then an adaptation field (with a length that is not right)
	for index, packet in enumerate(packets):
		if rng.random() < 0.05:
			packets[index] = packet[:3] + bytes([rng.choice((0x30, 0x20, 0x00, 0x10))]) + packet[4:]
	return packets


def ts_fuzz(satpi, args):
	"""Send malformed tables to the multicast group that a streamer session reads"""
	seed = args.seed if args.seed is not None else int(time.time())
	print('TS data: seed %d (repeat with --seed %d)' % (seed, seed))
	rng = random.Random(seed)

	# A streamer session that reads the group. The stream is read in a thread. The streamer can
	# still be used by a session of an earlier test (503), then try again.
	for _ in range(5):
		sock = socket.create_connection((satpi.host, satpi.http_port), timeout=5)
		sock.sendall(('GET /?%s HTTP/1.1\r\nHost: x\r\n\r\n' % STREAMER).encode())
		first = sock.recv(4096)
		if status(first) != 503:
			break
		sock.close()
		time.sleep(2.0)
	if status(first) != 200:
		sock.close()
		return 'the streamer session did not start (status %d), is the streamer input free?' % status(first)
	stop = threading.Event()

	def drain():
		sock.settimeout(1.0)
		while not stop.is_set():
			try:
				if sock.recv(65536) == b'':
					break
			except socket.timeout:
				continue
			except OSError:
				break

	thread = threading.Thread(target=drain, daemon=True)
	thread.start()
	time.sleep(1.0)

	sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
	sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
	if args.iface:
		sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(args.iface))

	counters = {}
	recent = []
	result = None
	try:
		sent = 0
		while sent < args.ts_count:
			packets = ts_iteration(rng, counters)
			batch = []
			index = 0
			while index < len(packets):
				count = rng.randint(1, 7)
				datagram = b''.join(packets[index:index + count])
				index += count
				sender.sendto(datagram, TS_GROUP)
				batch.append(datagram)
				sent += 1
			recent = (recent + [batch])[-10:]
			if sent % 100 < len(batch):
				time.sleep(0.05)
				if not satpi.alive():
					name = 'ts-fuzz-%d.hex' % seed
					with open(name, 'w') as output:
						for batch_data in recent:
							for datagram in batch_data:
								output.write(datagram.hex() + '\n')
					result = ('SatPI does not answer after about %d datagrams (%s). The last datagrams are in %s'
						% (sent, satpi.error, name))
					break
			time.sleep(0.002)
	finally:
		stop.set()
		sender.close()
		sock.close()
	return result


# --- Malformed DVB-API messages of a fake OSCam server

DVBAPI_SERVER_INFO = 0xFFFF0002
DVBAPI_ECM_INFO = 0xFFFF0003
DVBAPI_DMX_SET_FILTER = 0x403C6F2B
DVBAPI_DMX_STOP = 0x00006F2A
DVBAPI_CA_SET_DESCR = 0x40106F86
DVBAPI_CA_SET_PID = 0x40086F87


def msg_server_info(name=b'Fake OSCam'):
	return struct.pack('>IHB', DVBAPI_SERVER_INFO, 2, len(name)) + name


def msg_dmx_set_filter(adapter, demux=0, filter_number=0, pid=0x100):
	# 9 + 16 (filter) + 16 (mask) + 24 = 65 bytes
	return (struct.pack('>IBBBH', DVBAPI_DMX_SET_FILTER, adapter, demux, filter_number, pid)
		+ bytes(range(16)) + b'\xff' * 16 + bytes(24))


def msg_dmx_stop(adapter, demux=0, filter_number=0, pid=0x100):
	return struct.pack('>IBBBH', DVBAPI_DMX_STOP, adapter, demux, filter_number, pid)


def msg_ca_set_descr(adapter, index, parity):
	return struct.pack('>IBII', DVBAPI_CA_SET_DESCR, adapter, index, parity) + bytes(range(8))


def msg_ca_set_pid(adapter):
	return struct.pack('>IB', DVBAPI_CA_SET_PID, adapter) + bytes(8)


def msg_ecm_info(adapter, texts=(b'Card', b'Reader', b'Source', b'Protocol'), hops=1):
	data = struct.pack('>IBHHHII', DVBAPI_ECM_INFO, adapter, 1, 0x0604, 0x100, 0, 123)
	for text in texts:
		data += bytes([len(text)]) + text
	return data + bytes([hops])


def oscam_cases(rng):
	"""A list of (name, pieces). A piece is bytes, or (bytes, seconds to wait after it)."""
	cases = []

	def add(name, *pieces):
		cases.append((name, pieces))

	# Every adapter: the tuners, the virtual inputs (that have nothing to decrypt) and adapters that
	# do not exist
	for adapter in (0, 1, 7, 8, 9, 10, 11, 12, 13, 50, 127, 128, 200, 255):
		add('every message for adapter %d' % adapter, msg_dmx_set_filter(adapter), msg_dmx_stop(adapter),
			msg_ca_set_descr(adapter, 0, 0), msg_ecm_info(adapter), msg_ca_set_pid(adapter))
	# The parity is the index of an array of two
	for parity in (0, 1, 2, 3, 0xFF, 0x100, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF):
		add('CA_SET_DESCR with parity %#x' % parity, msg_ca_set_descr(0, 0, parity),
			msg_ca_set_descr(9, 1, parity), msg_ca_set_descr(10, 0x80000000, parity))
	# The PID of a filter (an index of the PID table)
	for pid in (0, 1, 0x1FFF, 0x2000, 0xFFFF):
		add('DMX_SET_FILTER with PID %#x' % pid, msg_dmx_set_filter(0, pid=pid), msg_dmx_set_filter(9, pid=pid))
	add('demux and filter numbers', msg_dmx_set_filter(0, 24, 14), msg_dmx_set_filter(0, 25, 15),
		msg_dmx_set_filter(0, 255, 255), msg_dmx_stop(0, 255, 255))
	# Texts of the maximum length, and empty texts
	add('ECM_INFO with texts of 255 bytes', msg_ecm_info(0, texts=(b'x' * 255,) * 4))
	add('ECM_INFO with empty texts', msg_ecm_info(0, texts=(b'',) * 4))
	add('SERVER_INFO with a name of 255 bytes', msg_server_info(b'n' * 255))
	add('SERVER_INFO without a name', msg_server_info(b''))
	# It is a stream: messages in pieces, together, and a message that is not complete
	whole = msg_dmx_set_filter(0) + msg_ca_set_descr(0, 0, 1) + msg_ecm_info(0) + msg_dmx_stop(0)
	add('messages in pieces of one byte', *[(whole[i:i + 1], 0.001) for i in range(len(whole))])
	add('messages in pieces of 7 bytes', *[(whole[i:i + 7], 0.005) for i in range(0, len(whole), 7)])
	add('four messages in one send', whole)
	for name, message in (('DMX_SET_FILTER', msg_dmx_set_filter(0)), ('CA_SET_DESCR', msg_ca_set_descr(0, 0, 0)),
			('ECM_INFO', msg_ecm_info(0)), ('SERVER_INFO', msg_server_info())):
		for cut in (1, 3, 4, 6, 8, len(message) - 1):
			if 0 < cut < len(message):
				add('%s, the rest comes later (%d of %d bytes)' % (name, cut, len(message)),
					(message[:cut], 0.3), message[cut:])
	# Data that is not a message
	add('an unknown command with data', struct.pack('>I', 0x12345678) + rnd_bytes(rng, 100), msg_dmx_stop(0))
	add('only zero bytes', bytes(300))
	add('only 0xFF bytes', b'\xff' * 5000)
	add('random bytes', rnd_bytes(rng, 3000))
	add('three bytes', b'\x40\x3c\x6f')
	for index in range(5):
		add('a known command, then random bytes (%d)' % index,
			msg_dmx_set_filter(0) + rnd_bytes(rng, rng.randint(1, 200)))
	# Many messages
	add('2000 messages', b''.join(msg_dmx_set_filter(0, filter_number=i % 15) for i in range(2000)))
	return cases


def local_ip_for(host):
	"""The address of this machine that is used to reach the host"""
	sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
	try:
		sock.connect((host, 9))
		return sock.getsockname()[0]
	finally:
		sock.close()


def oscam_values(xml):
	"""The OSCam settings of the settings, to show them"""
	values = {}
	for tag in ('OSCamIP', 'OSCamPORT', 'OSCamEnabled'):
		for element in ET.fromstring(xml).iter(tag):
			for value in element.iter('value'):
				values[tag] = value.text
	return values


def set_oscam_settings(xml, ip, port, enabled):
	"""The settings with the OSCam server, port and enabled. Returns (how many are found, xml)"""
	root = ET.fromstring(xml)
	found = 0
	for tag, text in (('OSCamIP', ip), ('OSCamPORT', str(port)), ('OSCamEnabled', 'true' if enabled else 'false')):
		for element in root.iter(tag):
			for value in element.iter('value'):
				value.text = text
				found += 1
	return found, ET.tostring(root, encoding='unicode', short_empty_elements=False)


def oscam_fuzz(satpi, args):
	"""Be an OSCam server for SatPI, and send it malformed DVB-API messages"""
	seed = args.seed if args.seed is not None else int(time.time())
	print('OSCam: seed %d (repeat with --seed %d)' % (seed, seed))
	rng = random.Random(seed)
	original = satpi.fetch_settings()
	ip = args.oscam_ip or local_ip_for(satpi.host)
	found, modified = set_oscam_settings(original, ip, args.oscam_port, True)
	if found != 3:
		print('OSCam: the settings have no OSCam elements, SatPI is built without LIBDVBCSA, skipped')
		return None
	print('OSCam: the settings of SatPI are %s now, they are set to %s:%d during the test and put back at the end'
		% (oscam_values(original), ip, args.oscam_port))

	server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
	server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
	server.bind(('', args.oscam_port))
	server.listen(1)
	connection = [None]

	def connect(seconds):
		"""Wait until SatPI connects, it tries again every few seconds"""
		if connection[0] is not None:
			connection[0].close()
			connection[0] = None
		server.settimeout(seconds)
		try:
			connection[0], _ = server.accept()
		except socket.timeout:
			return False
		connection[0].settimeout(5)
		try:
			connection[0].recv(4096)
		except socket.timeout:
			pass
		connection[0].sendall(msg_server_info())
		time.sleep(0.5)
		return True

	try:
		if satpi.post('/SatPI.xml', modified) != 204:
			return 'the OSCam settings could not be set'
		if not connect(20):
			return ('SatPI did not connect to %s:%d within 20 seconds. Is SatPI built with LIBDVBCSA=yes, '
				'can it reach this machine (--oscam-ip), and does a firewall allow port %d?'
				% (ip, args.oscam_port, args.oscam_port))
		for name, pieces in oscam_cases(rng):
			try:
				for piece in pieces:
					data, pause = piece if isinstance(piece, tuple) else (piece, 0)
					connection[0].sendall(data)
					if pause:
						time.sleep(pause)
			except OSError:
				# SatPI closed the connection, it connects again when it is still running
				if satpi.alive() and not connect(20):
					return 'SatPI closed the connection during: %s, and did not connect again' % name
			time.sleep(0.2)
			if not satpi.alive():
				return 'SatPI does not answer anymore after: %s (%s)' % (name, satpi.error)
		return None
	finally:
		if connection[0] is not None:
			connection[0].close()
		server.close()
		code = satpi.post('/SatPI.xml', original)
		if code == 204:
			print('OSCam: the settings of SatPI are put back')
		else:
			print('OSCam: WARNING, the settings could not be put back (answer %d). Set them yourself on the '
				'Configure page (OSCam): %s' % (code, oscam_values(original)))


def build_tests(satpi, args):
	"""A list of (name, function). A function returns a text when the test failed. SatPI that
	does not answer anymore after a test is also a failure."""
	tests = []

	def add(name, function):
		tests.append((name, function))

	# --- HTTP: a request that can not be used
	for value in ('99999999999', 'abc', '-5', '2000000'):
		add('HTTP Content-Length: %s' % value, lambda v=value: satpi.tcp(satpi.http_port,
			('POST /x HTTP/1.1\r\nHost: x\r\nContent-Length: %s\r\n\r\n' % v).encode(), 2.0))
	add('HTTP empty request', lambda: satpi.tcp(satpi.http_port, b'\r\n\r\n'))
	add('HTTP garbage', lambda: satpi.tcp(satpi.http_port, bytes(range(256)) * 20 + b'\r\n\r\n'))
	add('HTTP NUL in the path', lambda: satpi.tcp(satpi.http_port, b'GET /\x00 HTTP/1.1\r\n\r\n'))
	add('HTTP long path (70000)', lambda: satpi.get('/' + 'A' * 70000))
	add('HTTP many headers', lambda: satpi.tcp(satpi.http_port,
		b'GET / HTTP/1.1\r\n' + b'A: B\r\n' * 20000 + b'\r\n', 3.0))
	add('HTTP request without end', lambda: satpi.tcp(satpi.http_port,
		b'GET / HTTP/1.1\r\nHost: x\r\n', 5.0))

	# --- HTTP: files outside of the web directory
	for path in ('/../../../../etc/passwd', '/%2e%2e/%2e%2e/etc/passwd', '//etc/passwd',
			'/etc/passwd', '/..\\..\\etc\\passwd', '/x/../../etc/passwd'):
		def traversal(p=path):
			if b'root:' in satpi.get(p):
				return 'a file outside of the web directory was returned'
		add('HTTP path %s' % path, traversal)

	# --- HTTP: percent codes in the path (a code from %80 to %FF, a code that is not hex, a cut off code)
	def percent_paths():
		paths = ['/%C3%A9', '/%c3%a9', '/%1G', '/%', '/%C', '/%C3%', '/%%C3', '/%FF%FE%00', '/' + '%C3' * 5000]
		for path in paths:
			code = status(satpi.get(path))
			if code not in (400, 403, 404):
				return '%s: expected 400, 403 or 404, got %d' % (path[:40], code)
	add('HTTP percent codes (%C3%A9, %1G, %, ...)', percent_paths)

	# --- HTTP: stop and restart (never with the header, that would really stop SatPI)
	for path in ('/STOP', '/RESTART'):
		def without_header(p=path):
			code = status(satpi.tcp(satpi.http_port,
				('POST %s HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n' % p).encode()))
			if code != 403:
				return 'POST %s without the header: expected 403, got %d' % (p, code)
		add('HTTP POST %s without header' % path, without_header)

		def get_request(p=path):
			code = status(satpi.get(p))
			if code != 404:
				return 'GET %s: expected 404, got %d' % (p, code)
		add('HTTP GET %s' % path, get_request)

	# --- HTTP: the parameters of a stream
	for pids in ('100000', '-1', '8192', '8193', '99999999999', 'abc', '0,1,100000,-1,abc,2300',
			',,,', '-', '1e3'):
		add('HTTP pids=%s' % pids, lambda p=pids: satpi.stream_get('/?%s&pids=%s' % (STREAMER, p)))
	for query in ('freq=1e999&msys=dvbc', 'freq=99999999999&msys=dvbc',
			'freq=402&sr=99999999999&msys=dvbc&mtype=256qam', 'freq=402&bw=1e9&msys=dvbt',
			'src=99999999999&freq=11000&msys=dvbs2', 'fe=99999999999&msys=dvbc&freq=402',
			'stream=99999999999', 'plp=99999999999&isi=99999999999&msys=dvbt2&freq=402',
			'msys=streamer&uri=%22udp@239.1.1.1:abc%22',
			'msys=streamer&uri=%22udp@239.1.1.1:99999999999%22', 'msys=streamer&uri=%22udp@%22'):
		add('HTTP ?%s' % query, lambda q=query:
			(satpi.stream_get if 'msys=streamer' in q else satpi.get)('/?' + q))

	def multicast_get():
		code = status(satpi.get('/?%s&multicast=192.168.1.250,5004,5005,5' % STREAMER))
		if code != 403:
			return 'multicast to a unicast address: expected 403, got %d' % code
	add('HTTP multicast to a unicast address', multicast_get)

	# --- RTSP
	base = 'rtsp://%s:%d/?%s&pids=0' % (satpi.host, satpi.rtsp_port, STREAMER)
	add('RTSP garbage', lambda: satpi.tcp(satpi.rtsp_port, bytes(range(256)) * 20 + b'\r\n\r\n'))
	add('RTSP OPTIONS CSeq abc', lambda: satpi.rtsp('OPTIONS', '*', ['CSeq: abc']))
	add('RTSP OPTIONS CSeq 99999999999', lambda: satpi.rtsp('OPTIONS', '*', ['CSeq: 99999999999']))
	add('RTSP DESCRIBE', lambda: satpi.rtsp('DESCRIBE', 'rtsp://x/', ['CSeq: 1']))

	def expect(name, code, method='OPTIONS', uri='*', headers=('CSeq: 1',), raw=None, text=None):
		"""A RTSP request that must get this status (and a text in the reply). 'raw' is sent as it is."""
		def check():
			reply = satpi.tcp(satpi.rtsp_port, raw) if raw else satpi.rtsp(method, uri, list(headers))
			got = status(reply)
			if got != code:
				return 'expected %d, got %d' % (code, got)
			if text is not None and text not in reply:
				return 'the reply does not have %r' % text
		add(name, check)

	# A session that does not exist (a timeout, for example): the client has to make a new one
	expect('RTSP PLAY unknown session (454)', 454, 'PLAY', 'rtsp://x/stream=1',
		('CSeq: 1', 'Session: 99999999999'))
	expect('RTSP TEARDOWN unknown session (454)', 454, 'TEARDOWN', 'rtsp://x/stream=99999999999',
		('CSeq: 1', 'Session: abc'))
	# What SatPI does not support gets an answer, the client must not wait for it
	expect('RTSP version 2.0 (505)', 505, raw=b'OPTIONS * RTSP/2.0\r\nCSeq: 1\r\n\r\n')
	expect('RTSP version 9.9 (505)', 505, raw=b'DESCRIBE rtsp://x/ RTSP/9.9\r\nCSeq: 1\r\n\r\n')
	expect('RTSP Require header (551)', 551, 'OPTIONS', '*', ('CSeq: 1', 'Require: play.basic'),
		text=b'Unsupported: play.basic')
	# The text of a header comes back in the reply, @# codes in it must stay as they are
	expect('RTSP Require header with @# codes (551)', 551, 'OPTIONS', '*',
		('CSeq: 1', 'Require: @#1@#2@#3@#9'), text=b'Unsupported: @#1@#2@#3@#9')
	expect('RTSP GET_PARAMETER (501)', 501, 'GET_PARAMETER', 'rtsp://x/stream=1', ('CSeq: 1',),
		text=b'Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN')
	expect('RTSP DESCRIBE, Accept text/html (406)', 406, 'DESCRIBE', 'rtsp://x/',
		('CSeq: 1', 'Accept: text/html'))

	def describe_accept():
		# The media type is not case sensitive, and */* and application/* are fine
		for accept in ('Application/SDP', 'application/sdp', 'application/*', '*/*',
				'text/html, application/sdp'):
			code = status(satpi.rtsp('DESCRIBE', 'rtsp://x/', ['CSeq: 1', 'Accept: ' + accept]))
			if code == 406:
				return 'DESCRIBE with Accept: %s got 406' % accept
	add('RTSP DESCRIBE, Accept with SDP (not 406)', describe_accept)
	add('RTSP SETUP client_port 99999999999', lambda: satpi.rtsp_setup(base,
		['CSeq: 1', 'Transport: RTP/AVP;unicast;client_port=99999999999-5']))
	add('RTSP SETUP client_port 0', lambda: satpi.rtsp_setup(base,
		['CSeq: 1', 'Transport: RTP/AVP;unicast;client_port=0-0']))

	def bad_destination():
		code = status(satpi.rtsp('SETUP', base, ['CSeq: 1',
			'Transport: RTP/AVP;multicast;destination=192.168.1.250;port=5004-5005']))
		if code != 403:
			return 'multicast to a unicast address: expected 403, got %d' % code
	add('RTSP SETUP multicast to a unicast address', bad_destination)

	add('RTSP SETUP multicast ttl 99999999999', lambda: satpi.rtsp_setup(base,
		['CSeq: 1', 'Transport: RTP/AVP;multicast;destination=239.1.1.1;port=5004-5005;ttl=99999999999']))

	# --- SSDP
	if not args.no_ssdp:
		uuid = 'USN: uuid:abc::urn:ses-com:device:SatIPServer:1\r\n'
		for name, message in (
				('NOTIFY, USN too short', 'NOTIFY * HTTP/1.1\r\nUSN: x\r\n\r\n'),
				('NOTIFY, DEVICEID is not a number',
					'NOTIFY * HTTP/1.1\r\n' + uuid + 'DEVICEID.SES.COM: abc\r\n\r\n'),
				('NOTIFY, DEVICEID too big',
					'NOTIFY * HTTP/1.1\r\n' + uuid + 'DEVICEID.SES.COM: 99999999999999\r\n\r\n'),
				('NOTIFY, SERVER of two words',
					'NOTIFY * HTTP/1.1\r\n' + uuid + 'DEVICEID.SES.COM: 5\r\nSERVER: A B\r\n\r\n'),
				('M-SEARCH, USER-AGENT of two words',
					'M-SEARCH * HTTP/1.1\r\nST: urn:ses-com:device:SatIPServer:1\r\nUSER-AGENT: A B\r\n\r\n'),
				('M-SEARCH, DEVICEID of another device',
					'M-SEARCH * HTTP/1.1\r\nDEVICEID.SES.COM: 77\r\n\r\n'),
				('garbage', bytes(range(256)) * 4 + b'\r\n\r\n')):
			add('SSDP ' + name, lambda m=message: satpi.ssdp(m))

		def search_replies():
			# What SatPI answers to a search: ST and USN of every reply, and the max-age. A search
			# that gets no answer at all (the multicast does not arrive) is not checked.
			uuid = satpi.uuid()
			if not uuid:
				return 'the UUID of SatPI is not known (no <UDN> in desc.xml)'
			wanted = {
				'upnp:rootdevice': ['upnp:rootdevice'],
				'urn:ses-com:device:SatIPServer:1': ['urn:ses-com:device:SatIPServer:1'],
				'uuid:' + uuid: ['uuid:' + uuid],
				'ssdp:all': ['upnp:rootdevice', 'uuid:' + uuid, 'urn:ses-com:device:SatIPServer:1']}
			problems = []
			answered = False
			for target, expected in wanted.items():
				# Other devices can answer too, only the replies of SatPI (its UUID) count
				replies = {(r.get('ST'), r.get('USN')): r for r in satpi.ssdp_search(target)
					if uuid in r.get('USN', '')}
				if not replies:
					continue
				answered = True
				found = sorted(st or '' for st, _ in replies)
				if found != sorted(expected):
					problems.append('%s: replies with ST %s, expected %s' % (target, found, sorted(expected)))
				for (st, usn), reply in replies.items():
					right = 'uuid:' + uuid if (st or '').startswith('uuid:') else 'uuid:%s::%s' % (uuid, st)
					if usn != right:
						problems.append('%s: USN is %s, expected %s' % (target, usn, right))
					age = re.search(r'max-age\s*=\s*(\d+)', reply.get('CACHE-CONTROL', ''))
					if not age or int(age.group(1)) < 1800:
						problems.append('%s: CACHE-CONTROL is %r, expected max-age of 1800 or more'
							% (target, reply.get('CACHE-CONTROL')))
			if not answered:
				print('SSDP: no reply to any search, the multicast does not arrive (see --iface), not checked')
			return '; '.join(problems) if problems else None
		add('SSDP search replies (ssdp:all, rootdevice, uuid, SatIPServer)', search_replies)

	# --- A client that is too slow (SatPI gives up after about 15 seconds)
	if args.slow:
		def slow_client():
			start = time.time()
			try:
				with socket.create_connection((satpi.host, satpi.http_port), timeout=5) as sock:
					sock.sendall(b'GET /index.html HTTP/1.1\r\n')
					sock.settimeout(1.0)
					while time.time() - start < 25:
						try:
							sock.sendall(b'X-Slow: 1\r\n')
							if sock.recv(1) == b'':
								break
						except socket.timeout:
							pass
						time.sleep(2)
			except (ConnectionError, OSError):
				pass
			if time.time() - start >= 24:
				return 'the connection of a slow client was not closed within 24 seconds'
		add('HTTP slow client (25 s)', slow_client)

	# --- The settings
	if not args.no_settings:
		def post_without_header():
			code = satpi.post('/SatPI.xml', '<data/>', header=False)
			if code != 403:
				return 'POST of the settings without the header: expected 403, got %d' % code
		add('Settings POST without header', post_without_header)

		def web_path():
			original = satpi.fetch_settings()
			root = ET.fromstring(original)
			changed = 0
			for element in root.iter('webPath'):
				for value in element.iter('value'):
					value.text = '/'
					changed += 1
			if changed == 0:
				return 'the element webPath is not in the settings, this test shows nothing'
			satpi.post('/SatPI.xml', ET.tostring(root, encoding='unicode', short_empty_elements=False))
			leaked = b'root:' in satpi.get('/etc/passwd')
			satpi.post('/SatPI.xml', original)
			if leaked:
				return 'the web path could be changed: a file outside of the web directory was returned'
		add('Settings: webPath /', web_path)

		def numbers_test():
			# For every kind of wrong number: post the settings with that number in every number
			# input, and check that nothing is accepted. The settings are restored after each kind.
			# (A number with text behind it, like 1e999, is read as 1, as std::stoi did.)
			original = satpi.fetch_settings()
			before = numbers(original)
			kinds = (
				('above the maximum', lambda lo, hi: None if hi is None else str(hi + 1)),
				('below the minimum', lambda lo, hi: None if lo is None else str(lo - 1)),
				('99999999999', lambda lo, hi: '99999999999'),
				('2147483648', lambda lo, hi: '2147483648'),
				('4294967296', lambda lo, hi: '4294967296'),
				('-1', lambda lo, hi: '-1'),
				('abc', lambda lo, hi: 'abc'),
				('empty', lambda lo, hi: ''))
			failures = []
			for name, make_value in kinds:
				code = satpi.post('/SatPI.xml', mutated(original, make_value))
				if code != 204:
					failures.append('%s: the answer was %d (an error while reading the settings?)' % (name, code))
				if not satpi.alive():
					return 'SatPI stopped with the number %s in every number input' % name
				after = numbers(satpi.fetch_settings())
				accepted = [path for path in before if before[path] != after.get(path)]
				if accepted:
					failures.append('%s was accepted: %s' % (name, ', '.join(accepted)))
				satpi.post('/SatPI.xml', original)
			if failures:
				return '; '.join(failures)
		add('Settings: wrong numbers in every number input', numbers_test)

	# --- Malformed TS data (the tables) over the streamer input, only with --ts
	if args.ts:
		add('TS data: malformed tables over the streamer (%d datagrams)' % args.ts_count,
			lambda: ts_fuzz(satpi, args))

	# --- Malformed DVB-API messages of a fake OSCam server, only with --oscam
	if args.oscam:
		add('OSCam: malformed DVB-API messages of a fake server', lambda: oscam_fuzz(satpi, args))

	return tests


def main():
	parser = argparse.ArgumentParser(description='Send malformed requests to a running SatPI')
	parser.add_argument('--host', default='127.0.0.1')
	parser.add_argument('--http-port', type=int, default=8875)
	parser.add_argument('--rtsp-port', type=int, default=554)
	parser.add_argument('--iface', default='', help='address to send the SSDP messages from')
	parser.add_argument('--slow', action='store_true', help='also test a client that is too slow')
	parser.add_argument('--no-ssdp', action='store_true')
	parser.add_argument('--no-settings', action='store_true')
	parser.add_argument('--ts', action='store_true', help='also send malformed TS data (tables)')
	parser.add_argument('--ts-count', type=int, default=3000, help='number of UDP datagrams for --ts')
	parser.add_argument('--seed', type=int, default=None, help='seed of the random TS data, to repeat a run')
	parser.add_argument('--stop', action='store_true', help='end with a STOP and wait until SatPI is gone')
	parser.add_argument('--oscam', action='store_true', help='also be a fake OSCam server that sends malformed messages')
	parser.add_argument('--oscam-ip', default='', help='the address of this machine for SatPI (default: found)')
	parser.add_argument('--oscam-port', type=int, default=15111, help='the port of the fake OSCam server')
	args = parser.parse_args()

	satpi = Satpi(args.host, args.http_port, args.rtsp_port, args.iface)
	if not satpi.alive():
		print('SatPI does not answer on %s' % satpi.url('/SatPI.xml'))
		print('Reason: %s' % satpi.error)
		print('Nothing is sent, so this is not caused by the tests. Is SatPI running?')
		return 2

	# SatPI can be restarting (a RESTART just before this), then it answers for a moment and is
	# gone again. Start when it has answered three times in a row (for at most 30 seconds).
	stable = 0
	deadline = time.time() + 30
	while stable < 3 and time.time() < deadline:
		stable = stable + 1 if satpi.alive() else 0
		time.sleep(1)
	if stable < 3:
		print('SatPI does not answer steadily on %s (%s), not started' % (satpi.url('/SatPI.xml'), satpi.error))
		return 2

	# Show which version is tested (a copy of this output then always tells it)
	version = satpi.version()
	if version:
		print('Testing SatPI %s at %s' % (version, satpi.url('/')))
		if not args.no_ssdp or args.ts:
			print('Multicast data (SSDP, TS) is sent from %s' % (args.iface or 'the default network card'))
	else:
		print('Warning: the version of SatPI is not known (no appdata/appversion in SatPI.xml)')
		version = 'unknown version'
	print('')

	failed = 0
	for name, function in build_tests(satpi, args):
		note = ''
		error = None
		try:
			error = function()
		except Exception as exception:
			# A connection that is closed is fine, the check below decides
			note = ' (%s)' % type(exception).__name__
		time.sleep(0.2)
		stopped = not satpi.alive()
		if isinstance(error, str):
			result = 'FAIL: ' + error
		elif stopped and satpi.garbage:
			result = 'FAIL: SatPI answers with other data in front of the HTTP reply (TS data of a stream?)'
		elif stopped:
			result = 'FAIL: SatPI does not answer anymore'
		else:
			result = 'ok'
		if result != 'ok':
			failed += 1
		print('%-60s %s%s' % (name, result, note))
		sys.stdout.flush()
		if stopped:
			if satpi.garbage:
				print('SatPI is still running, but its answer does not start with a HTTP reply, stopping here (%s)' % satpi.error[:200])
			else:
				print('SatPI is not running anymore, stopping here (%s)' % satpi.error)
			break

	if args.stop and satpi.alive():
		error = satpi.stop()
		print('%-60s %s' % ('STOP', 'FAIL: ' + error if error else 'ok (SatPI is stopped)'))
		if error:
			failed += 1

	print('\n%s (SatPI %s)' % ('All tests passed' if failed == 0 else '%d test(s) failed' % failed, version))
	return 1 if failed else 0


if __name__ == '__main__':
	sys.exit(main())
