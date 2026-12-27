#!/usr/bin/env python3
"""
Script tests for the ugc-manifest branch: the UGC icon HTTP server and the master's supervision of the UgcServer.

Covers the in-client test plan items that need no game client:
  http      (safe)        icon served (200, bytes and checksum), keep-alive, case and folder of the URL,
                          empty 404 for every bad path (traversal, wrong bucket, bad id length, other extensions,
                          /api, /ws, other methods), not-found cache, deleted icon file (row kept), too-big file,
                          chat web API still answers (Web.cpp is shared)                      plan 1*, 17, 25
  limits    (disruptive)  over 16 KiB request, 33rd connection from one address, idle 30 s, 429 past the burst.
                          127.0.0.1 is rate limited for ~30 s afterwards, so an in-game client on it can't download.
                                                                                               plan 26, 27
  supervise (disruptive)  kill -9 the UgcServer: restarted at once; SIGSTOP it: replaced after ~10 s;
                          master logs the worlds being told down and up                        plan 11, 13
  second    (safe-ish)    a second UgcServer on the same port tries 10 times and exits, the running one is untouched
                                                                                               plan 21
  unit      (safe)        runs the branch's ctest suites
  shutdown  (stops all)   SIGINT the master: nothing of this build is left running              plan 20
                          Only runs when named; "all" leaves it out.

Not covered (need a game client or a config change and restart): rendering, the manifest packets from a real client
(28-30), ugc_http_port=0 / ugc_manifest=0, bad renderer path, firewall, Windows process handling.

Run it in WSL (or Linux) from anywhere:
  python3 tests/ugc/ugc_server_test.py                 # http + unit
  python3 tests/ugc/ugc_server_test.py all             # everything but shutdown
  python3 tests/ugc/ugc_server_test.py limits supervise
  python3 tests/ugc/ugc_server_test.py --build /path/to/build http

The http phase adds one kind 0 row to ugc_file_checksums and one icon file under ugc_output_dir/models for a random
unused id, and removes both when done.
"""

import argparse
import hashlib
import os
import random
import re
import shutil
import signal
import socket
import sqlite3
import struct
import subprocess
import sys
import threading
import time
import zlib
from pathlib import Path

# ---------------------------------------------------------------------------------------------------------------------
# Results
# ---------------------------------------------------------------------------------------------------------------------

g_Passed = 0
g_Failed = []
g_Skipped = []


def Check(condition, name, detail=""):
	global g_Passed
	if condition:
		g_Passed += 1
		print(f"  PASS  {name}")
	else:
		g_Failed.append(name)
		print(f"  FAIL  {name}" + (f"  ({detail})" if detail else ""))
	return condition


def Skip(name, why):
	g_Skipped.append(name)
	print(f"  SKIP  {name}  ({why})")


def Section(title):
	print(f"\n== {title}")


# ---------------------------------------------------------------------------------------------------------------------
# Config, the way dConfig reads it: DLU_CONFIG_DIR or the binary folder, shared then own ini, env overrides each key
# ---------------------------------------------------------------------------------------------------------------------

# The environment the servers run with: the running master's, so its DLU_CONFIG_DIR and overrides are used, then this shell's
g_Env = dict(os.environ)


class Config:
	def __init__(self, buildDir, fileName):
		# Relative to the binary folder like dConfig, where an absolute one replaces it
		configDir = Path(buildDir) / g_Env.get("DLU_CONFIG_DIR", "")
		self.configDir = configDir
		self.values = {}
		for name in ("sharedconfig.ini", fileName):
			path = configDir / name
			if not path.exists():
				continue
			for line in path.read_text(errors="replace").splitlines():
				line = line.strip()
				if not line or line.startswith("#") or "=" not in line:
					continue
				key, value = line.split("=", 1)
				self.values[key.strip()] = value.strip()

	def Get(self, key, default=""):
		return g_Env.get(key.upper(), self.values.get(key, default))


# ---------------------------------------------------------------------------------------------------------------------
# Database: the mysql client, or sqlite3 for a SQLite setup
# ---------------------------------------------------------------------------------------------------------------------

class Db:
	def __init__(self, config, buildDir):
		self.type = config.Get("database_type", "sqlite")
		self.config = config
		if self.type == "sqlite":
			path = Path(config.Get("sqlite_database_path", "resServer/dlu.sqlite"))
			self.sqlitePath = path if path.is_absolute() else buildDir / path

	def Query(self, sql, params=()):
		if self.type == "sqlite":
			with sqlite3.connect(self.sqlitePath, timeout=10) as connection:
				return [tuple(str(v) for v in row) for row in connection.execute(sql.replace("%s", "?"), params).fetchall()]

		# Only ints and fixed hex strings are ever bound here, so quoting by hand is safe
		for param in params:
			sql = sql.replace("%s", str(param) if isinstance(param, int) else "'" + re.sub(r"[^0-9a-zA-Z_.]", "", param) + "'", 1)
		host = self.config.Get("mysql_host", "localhost")
		port = "3306"
		if host.startswith("tcp://"):
			host = host[len("tcp://"):].split("/")[0]
		if ":" in host:
			host, port = host.rsplit(":", 1)
		# localhost would make the client use a unix socket
		if host == "localhost":
			host = "127.0.0.1"
		env = dict(os.environ, MYSQL_PWD=self.config.Get("mysql_password"))
		env.pop("MYSQL_HOST", None)
		result = subprocess.run(["mysql", "--protocol=TCP", "-h", host, "-P", port, "-u", self.config.Get("mysql_username"),
			"-D", self.config.Get("mysql_database"), "-N", "-B", "-e", sql], env=env, capture_output=True, text=True, timeout=30)
		if result.returncode != 0:
			raise RuntimeError(f"mysql failed: {result.stderr.strip()}")
		return [tuple(line.split("\t")) for line in result.stdout.splitlines() if line]


# ---------------------------------------------------------------------------------------------------------------------
# HTTP over raw sockets, so paths go out exactly as written and keep-alive and pipelining can be tested
# ---------------------------------------------------------------------------------------------------------------------

class Response:
	def __init__(self, status, reason, headers, body):
		self.status = status
		self.reason = reason
		self.headers = headers
		self.body = body

	def __repr__(self):
		return f"{self.status} {self.reason} {self.headers.get('content-type', '')} {len(self.body)} bytes"


class Connection:
	def __init__(self, host, port, timeout=5.0):
		self.sock = socket.create_connection((host, port), timeout=timeout)
		self.buffer = b""

	def Close(self):
		try:
			self.sock.close()
		except OSError:
			pass

	def Send(self, data):
		self.sock.sendall(data)

	def _Fill(self):
		chunk = self.sock.recv(65536)
		if not chunk:
			raise ConnectionError("closed")
		self.buffer += chunk

	def ReadResponse(self):
		while b"\r\n\r\n" not in self.buffer:
			self._Fill()
		head, self.buffer = self.buffer.split(b"\r\n\r\n", 1)
		lines = head.decode("latin-1").split("\r\n")
		parts = lines[0].split(" ", 2)
		status = int(parts[1])
		reason = parts[2] if len(parts) > 2 else ""
		headers = {}
		for line in lines[1:]:
			if ":" in line:
				key, value = line.split(":", 1)
				headers[key.strip().lower()] = value.strip()
		length = int(headers.get("content-length", "0"))
		while len(self.buffer) < length:
			self._Fill()
		body, self.buffer = self.buffer[:length], self.buffer[length:]
		return Response(status, reason, headers, body)

	def IsClosed(self, waitSeconds):
		"""Whether the server closes it within waitSeconds, without sending a response"""
		self.sock.settimeout(waitSeconds)
		try:
			return self.sock.recv(65536) == b""
		except socket.timeout:
			return False
		except OSError:
			return True


def Get(host, port, path, method="GET", extraHeaders="", body=b"", contentLength=True):
	connection = Connection(host, port)
	try:
		request = f"{method} {path} HTTP/1.1\r\nHost: {host}:{port}\r\n{extraHeaders}"
		if contentLength and (method != "GET" or body):
			request += f"Content-Length: {len(body)}\r\n"
		request += "Connection: close\r\n\r\n"
		connection.Send(request.encode("latin-1") + body)
		return connection.ReadResponse()
	finally:
		connection.Close()


def RequestLine(host, port, path):
	return f"GET {path} HTTP/1.1\r\nHost: {host}:{port}\r\n\r\n".encode("latin-1")


# ---------------------------------------------------------------------------------------------------------------------
# Icons
# ---------------------------------------------------------------------------------------------------------------------

def IconUrl(blueprintId, folder="3dservices", userMade="BrickModels/UserMade", extension="dds"):
	return f"/{folder}/{userMade}/{blueprintId % 1000:03d}/{blueprintId:020d}.{extension}.sd0"


def MakeSd0(data):
	out = b"sd0\x01\xff"
	for start in range(0, len(data), 256 * 1024):
		compressed = zlib.compress(data[start:start + 256 * 1024])
		out += struct.pack("<I", len(compressed)) + compressed
	return out


def ReadSd0(data):
	if not data.startswith(b"sd0\x01\xff"):
		raise ValueError("no sd0 header")
	offset = 5
	out = b""
	while offset < len(data):
		(length,) = struct.unpack_from("<I", data, offset)
		offset += 4
		out += zlib.decompress(data[offset:offset + length])
		offset += length
	return out


def IconPath(outputDir, isCombination, storageId):
	return outputDir / ("modular" if isCombination else "models") / f"{storageId % 1000:03d}" / str(storageId) / "icon.dds.sd0"


# ---------------------------------------------------------------------------------------------------------------------
# Processes and logs
# ---------------------------------------------------------------------------------------------------------------------

def ProcessesOf(binary):
	"""pids running this exact binary"""
	pids = []
	for entry in Path("/proc").iterdir():
		if not entry.name.isdigit():
			continue
		try:
			if Path(os.readlink(entry / "exe")) == binary:
				pids.append(int(entry.name))
		except OSError:
			pass
	return pids


def IsRunning(pid):
	try:
		state = (Path("/proc") / str(pid) / "stat").read_text().rsplit(")", 1)[1].split()[0]
		return state != "Z"
	except OSError:
		return False


def ParentOf(pid):
	try:
		return int((Path("/proc") / str(pid) / "stat").read_text().rsplit(")", 1)[1].split()[1])
	except OSError:
		return 0


def UgcServerPid(buildDir, masterPid):
	pids = [pid for pid in ProcessesOf(buildDir / "UgcServer") if ParentOf(pid) == masterPid and IsRunning(pid)]
	return pids[0] if len(pids) == 1 else None


def WaitFor(predicate, timeout, interval=0.1):
	end = time.monotonic() + timeout
	while time.monotonic() < end:
		value = predicate()
		if value:
			return value
		time.sleep(interval)
	return predicate()


class LogWatcher:
	"""Reads what the newest log of a server gains after it is made"""

	def __init__(self, folder):
		logs = sorted(folder.glob("*.log"), key=lambda path: path.stat().st_mtime) if folder.exists() else []
		self.path = logs[-1] if logs else None
		self.offset = self.path.stat().st_size if self.path else 0

	def Text(self):
		if not self.path:
			return ""
		with open(self.path, "rb") as file:
			file.seek(self.offset)
			return file.read().decode("utf-8", "replace")

	def WaitForLines(self, patterns, timeout):
		"""The master flushes its log every 15 s, so wait that long for its lines"""
		WaitFor(lambda: all(re.search(pattern, self.Text()) for pattern in patterns), timeout, 1.0)
		text = self.Text()
		return {pattern: bool(re.search(pattern, text)) for pattern in patterns}


def IsServing(host, port):
	try:
		return Get(host, port, "/").status == 404
	except OSError:
		return False


# ---------------------------------------------------------------------------------------------------------------------
# Phases
# ---------------------------------------------------------------------------------------------------------------------

def EmptyNotFound(response):
	return response.status == 404 and response.body == b"" and response.headers.get("content-type") == "text/plain"


def PhaseHttp(ctx):
	host, port, db, outputDir = ctx.host, ctx.port, ctx.db, ctx.outputDir

	Section("HTTP: bad paths get an empty 404")
	if not IsServing(host, port):
		Check(False, f"UgcServer answers on {host}:{port}", "nothing listening; is the master running?")
		return

	# An id no one has, so the server caches it as not found
	blueprintId = 0
	for _ in range(20):
		candidate = 1152921599000000000 + random.randrange(1, 999999)
		if not db.Query("SELECT 1 FROM ugc_file_checksums WHERE kind = 0 AND storage_id = %s", (candidate,)) \
			and not db.Query("SELECT 1 FROM ugc_modular_build WHERE ugc_id = %s", (candidate,)):
			blueprintId = candidate
			break
	if not blueprintId:
		Check(False, "found an unused test id")
		return
	print(f"  test blueprint id {blueprintId}")

	reference = Get(host, port, IconUrl(blueprintId))
	Check(EmptyNotFound(reference), "unknown blueprint: empty text/plain 404", repr(reference))

	bucket = blueprintId % 1000
	wrongBucket = (bucket + 1) % 1000
	idText = f"{blueprintId:020d}"
	probes = {
		"root": "/",
		"chat API path": "/api/v1/players",
		"chat API announce": "/api/v1/announce",
		"traversal ../": "/3dservices/BrickModels/UserMade/../../../sharedconfig.ini",
		"traversal in id": f"/3dservices/BrickModels/UserMade/{bucket:03d}/../../../../sharedconfig.ini.dds.sd0",
		"traversal %2e%2e": f"/3dservices/BrickModels/UserMade/%2e%2e/%2e%2e/{idText}.dds.sd0",
		"traversal %2f": f"/3dservices/BrickModels/UserMade/{bucket:03d}/..%2f..%2f{idText[6:]}.dds.sd0",
		"encoded slash in bucket": f"/3dservices/BrickModels/UserMade/{bucket:03d}%2f{idText}.dds.sd0",
		"wrong bucket": f"/3dservices/BrickModels/UserMade/{wrongBucket:03d}/{idText}.dds.sd0",
		"2 digit bucket": f"/3dservices/BrickModels/UserMade/{bucket % 100:02d}/{idText}.dds.sd0",
		"4 digit bucket": f"/3dservices/BrickModels/UserMade/0{bucket:03d}/{idText}.dds.sd0",
		"19 digit id": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{blueprintId:019d}.dds.sd0",
		"21 digit id": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{blueprintId:021d}.dds.sd0",
		"id 0": "/3dservices/BrickModels/UserMade/000/00000000000000000000.dds.sd0",
		"negative id": "/3dservices/BrickModels/UserMade/001/-0000000000000000001.dds.sd0",
		"id past int64": "/3dservices/BrickModels/UserMade/999/99999999999999999999.dds.sd0",
		"letters in id": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{idText[:-2]}ab.dds.sd0",
		"txt extension": IconUrl(blueprintId, extension="txt"),
		"no .sd0": IconUrl(blueprintId)[:-4],
		".sd0x": IconUrl(blueprintId) + "x",
		"no UserMade folder": f"/3dservices/BrickModels/{bucket:03d}/{idText}.dds.sd0",
		"double extension": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{idText}.dds.dds.sd0",
		"sd0 only": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{idText}.sd0",
		"NUL byte": f"/3dservices/BrickModels/UserMade/{bucket:03d}/{idText}%00.dds.sd0",
	}
	for name, path in probes.items():
		try:
			response = Get(host, port, path)
			Check(EmptyNotFound(response) and response.headers == reference.headers and response.reason == reference.reason,
				f"{name}: same empty 404", repr(response))
		except OSError as error:
			# Closing is also fine: nothing is told
			Check(isinstance(error, ConnectionError), f"{name}: same empty 404 or closed", repr(error))

	response = Get(host, port, "/ws", extraHeaders="Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n")
	Check(EmptyNotFound(response), "/ws upgrade: no WebSocket, empty 404", repr(response))

	Section("HTTP: icon served")
	# Not found is cached for 10 s, so a new icon is first seen up to 10 s late
	iconData = b"DDS " + bytes(random.getrandbits(8) for _ in range(4096)) + b"\0" * 12284
	md5 = hashlib.md5(iconData).hexdigest()
	sd0 = MakeSd0(iconData)
	iconPath = IconPath(outputDir, False, blueprintId)
	created = []
	for folder in reversed([iconPath.parent, iconPath.parent.parent, iconPath.parent.parent.parent]):
		if not folder.exists():
			created.append(folder)
	try:
		iconPath.parent.mkdir(parents=True, exist_ok=True)
		iconPath.write_bytes(sd0)
		db.Query("INSERT INTO ugc_file_checksums (kind, storage_id, file, md5, size) VALUES (0, %s, 'icon.dds', %s, %s)",
			(blueprintId, md5, len(iconData)))

		response = Get(host, port, IconUrl(blueprintId))
		Check(response.status == 404, "new icon within 10 s of a miss: still 404 (cached miss)", repr(response))
		print("  waiting 11 s for the cached miss to expire")
		time.sleep(11)

		response = Get(host, port, IconUrl(blueprintId))
		Check(response.status == 200, "icon: 200", repr(response))
		Check(response.headers.get("content-type") == "application/octet-stream", "icon: application/octet-stream", repr(response))
		Check(response.body == sd0, "icon: body is the file on disk", f"{len(response.body)} vs {len(sd0)} bytes")
		try:
			inflated = ReadSd0(response.body)
			Check(hashlib.md5(inflated).hexdigest() == md5 and len(inflated) == len(iconData), "icon: inflated md5 and size match the database row")
		except (ValueError, zlib.error) as error:
			Check(False, "icon: inflates", repr(error))

		variants = {
			"lower case path": IconUrl(blueprintId, userMade="brickmodels/usermade"),
			"upper case path": IconUrl(blueprintId, folder="3DSERVICES", userMade="BRICKMODELS/USERMADE"),
			"other UGCSERVERDIR": IconUrl(blueprintId, folder="some/other/dir"),
			"query string": IconUrl(blueprintId) + "?x=1",
		}
		for name, path in variants.items():
			response = Get(host, port, path)
			Check(response.status == 200 and response.body == sd0, f"{name}: 200", repr(response))

		for extension in ("lxfml", "nif", "hkx"):
			Check(EmptyNotFound(Get(host, port, IconUrl(blueprintId, extension=extension))), f".{extension} of an icon blueprint: empty 404")

		for method in ("POST", "PUT", "DELETE", "PATCH"):
			response = Get(host, port, IconUrl(blueprintId), method=method)
			Check(EmptyNotFound(response), f"{method} with Content-Length: empty 404", repr(response))
		try:
			response = Get(host, port, IconUrl(blueprintId), method="POST", contentLength=False)
			Check(response.status in (404, 411) and response.body == b"", "POST without Content-Length: 404 or 411, no body", repr(response))
		except ConnectionError:
			Check(True, "POST without Content-Length: closed")

		Section("HTTP: keep-alive")
		connection = Connection(host, port)
		try:
			connection.Send(RequestLine(host, port, IconUrl(blueprintId)) + RequestLine(host, port, "/nope") + RequestLine(host, port, IconUrl(blueprintId)))
			answers = [connection.ReadResponse() for _ in range(3)]
			Check([answer.status for answer in answers] == [200, 404, 200] and answers[2].body == sd0,
				"3 pipelined requests on one connection: 200, 404, 200", repr(answers))
			time.sleep(0.5)
			connection.Send(RequestLine(host, port, IconUrl(blueprintId)))
			Check(connection.ReadResponse().status == 200, "a later request on the same connection is answered")
		except OSError as error:
			Check(False, "keep-alive", repr(error))
		finally:
			connection.Close()

		Section("HTTP: icon file problems (plan 17)")
		ugcLog = LogWatcher(ctx.buildDir / "logs" / "UgcServer")
		iconPath.write_bytes(b"\0" * (4 * 1024 * 1024 + 1))
		Check(EmptyNotFound(Get(host, port, IconUrl(blueprintId))), "file over 4 MiB: empty 404")
		iconPath.write_bytes(sd0)
		Check(Get(host, port, IconUrl(blueprintId)).status == 200, "file put back: 200 again")
		iconPath.unlink()
		Check(EmptyNotFound(Get(host, port, IconUrl(blueprintId))), "file deleted, row kept: empty 404")
		Check(IsServing(host, port), "UgcServer still answers")
		lines = ugcLog.WaitForLines([rf"The icon of blueprint {blueprintId} is not at"], 35)
		Check(all(lines.values()), "UgcServer logged the missing file (log flushes every 30 s)")
	finally:
		db.Query("DELETE FROM ugc_file_checksums WHERE kind = 0 AND storage_id = %s AND file = 'icon.dds'", (blueprintId,))
		if iconPath.exists():
			iconPath.unlink()
		for folder in [iconPath.parent] + list(reversed(created)):
			try:
				folder.rmdir()
			except OSError:
				pass

	Section("Chat web API still works (Web.cpp is shared)")
	chat = Config(ctx.buildDir, "chatconfig.ini")
	if chat.Get("web_server_enabled", "0") != "1":
		Skip("chat web API", "web_server_enabled is not 1 in chatconfig.ini")
		return
	chatHost = chat.Get("web_server_listen_ip", "127.0.0.1")
	chatHost = "127.0.0.1" if chatHost == "0.0.0.0" else chatHost
	chatPort = int(chat.Get("web_server_listen_port", "2005"))
	try:
		response = Get(chatHost, chatPort, "/api/v1/players")
		Check(response.status in (200, 204) and response.headers.get("content-type") == "application/json", "chat /api/v1/players: JSON", repr(response))
		response = Get(chatHost, chatPort, "/api/v1/nope")
		Check(response.status == 404 and b"Not Found" in response.body and response.headers.get("content-type") == "application/json",
			"chat unknown route: JSON 404", repr(response))
		response = Get(chatHost, chatPort, IconUrl(blueprintId))
		Check(response.status == 404 and response.headers.get("content-type") == "application/json", "chat does not serve icons", repr(response))
	except OSError as error:
		Check(False, f"chat web API on {chatHost}:{chatPort}", repr(error))


def PhaseLimits(ctx):
	host, port = ctx.host, ctx.port
	if not IsServing(host, port):
		Check(False, f"UgcServer answers on {host}:{port}")
		return

	Section("Limits: request size (plan 26)")
	connection = Connection(host, port)
	try:
		connection.Send(b"GET / HTTP/1.1\r\nX-Pad: " + b"a" * (15 * 1024))
		Check(not connection.IsClosed(1.5), "15 KiB unfinished request: kept open")
		connection.Send(b"a" * (2 * 1024))
		Check(connection.IsClosed(3), "over 16 KiB unfinished request: closed")
	except OSError:
		Check(True, "over 16 KiB unfinished request: closed (reset)")
	finally:
		connection.Close()

	# Ends in the read that takes it past the limit, so mongoose finishes it before the size check on reads
	connection = Connection(host, port)
	try:
		connection.Send(b"GET / HTTP/1.1\r\nX-Pad: " + b"a" * (15 * 1024))
		time.sleep(0.5)
		connection.Send(b"a" * (5 * 1024) + b"\r\n\r\n")
		Check(connection.IsClosed(3), "over 16 KiB finished request: closed unanswered")
	except OSError:
		Check(True, "over 16 KiB finished request: closed (reset)")
	finally:
		connection.Close()

	Section("Limits: connections per address (plan 26)")
	connections = []
	try:
		for _ in range(33):
			connections.append(Connection(host, port))
			time.sleep(0.02)
		time.sleep(0.5)
		answered = 0
		closed = 0
		for connection in connections:
			try:
				connection.Send(RequestLine(host, port, "/"))
				connection.ReadResponse()
				answered += 1
			except OSError:
				closed += 1
		Check(answered == 32 and closed == 1, "33 connections from one address: 32 answered, 1 closed", f"{answered} answered, {closed} closed")
	finally:
		for connection in connections:
			connection.Close()
	time.sleep(0.5)
	Check(IsServing(host, port), "a new connection works once they are closed")

	Section("Limits: idle connections closed after 30 s (plan 26)")
	results = {}

	def Idle(name, prefix):
		connection = Connection(host, port)
		try:
			start = time.monotonic()
			if prefix:
				connection.Send(prefix)
				if prefix.endswith(b"\r\n\r\n"):
					connection.ReadResponse()
			connection.sock.settimeout(45)
			try:
				data = connection.sock.recv(65536)
				results[name] = (data == b"", time.monotonic() - start)
			except socket.timeout:
				results[name] = (False, time.monotonic() - start)
			except OSError:
				results[name] = (True, time.monotonic() - start)
		finally:
			connection.Close()

	threads = [
		threading.Thread(target=Idle, args=("silent", b"")),
		threading.Thread(target=Idle, args=("half a request", b"GET / HTTP/1.1\r\nHost: x")),
		threading.Thread(target=Idle, args=("after a request", RequestLine(host, port, "/"))),
	]
	print("  waiting ~30 s")
	for thread in threads:
		thread.start()
	for thread in threads:
		thread.join()
	# A worker that failed before it got a result recorded nothing, and its exception doesn't reach join
	for name in ("silent", "half a request", "after a request"):
		if name not in results:
			Check(False, f"idle {name}: closed at ~30 s", "its connection failed before it could wait")
			continue
		closed, seconds = results[name]
		Check(closed and 28 <= seconds <= 36, f"idle {name}: closed at ~30 s", f"closed={closed} after {seconds:.1f} s")

	Section("Limits: 429 past the burst (plan 27)")
	# The idle test let the bucket refill
	connection = Connection(host, port, timeout=10)
	firstLimited = None
	sent = 0
	start = time.monotonic()
	try:
		while sent < 4000 and firstLimited is None:
			batch = 100
			connection.Send(RequestLine(host, port, "/") * batch)
			for index in range(batch):
				if connection.ReadResponse().status == 429 and firstLimited is None:
					firstLimited = sent + index + 1
			sent += batch
	except OSError as error:
		Check(False, "rate limit run", repr(error))
	finally:
		connection.Close()
	elapsed = time.monotonic() - start
	allowed = 2048 + 64 * elapsed
	Check(firstLimited is not None and 2040 <= firstLimited <= allowed + 64,
		"first 429 after the 2048 burst", f"first 429 at request {firstLimited}, {elapsed:.1f} s, up to ~{allowed:.0f} allowed")
	time.sleep(0.5)
	response = Get(host, port, "/")
	Check(response.status == 404, "refills at 64/s: answered again half a second later", repr(response))
	Check(IsServing(host, port), "UgcServer still answers")
	print("  note: 127.0.0.1 is back to a full burst in ~32 s")


def FindMaster(buildDir):
	masters = [pid for pid in ProcessesOf(buildDir / "MasterServer") if IsRunning(pid)]
	return masters[0] if len(masters) == 1 else None


def PhaseSupervise(ctx):
	host, port, buildDir = ctx.host, ctx.port, ctx.buildDir
	masterPid = FindMaster(buildDir)
	if not masterPid:
		Skip("supervise", f"no single running {buildDir / 'MasterServer'}")
		return
	oldPid = UgcServerPid(buildDir, masterPid)
	if not oldPid:
		Check(False, "master runs one UgcServer")
		return

	Section("Supervise: UgcServer killed (plan 11)")
	masterLog = LogWatcher(buildDir / "logs" / "MasterServer")
	os.kill(oldPid, signal.SIGKILL)
	start = time.monotonic()
	newPid = WaitFor(lambda: (pid := UgcServerPid(buildDir, masterPid)) and pid != oldPid and pid, 10)
	restartSeconds = time.monotonic() - start
	Check(bool(newPid) and restartSeconds < 3, "started again at once", f"pid {newPid} after {restartSeconds:.1f} s")
	Check(not IsRunning(oldPid), "killed one reaped")
	Check(WaitFor(lambda: IsServing(host, port), 15, 0.25), "serves again")
	Check(FindMaster(buildDir) == masterPid, "master still running")
	lines = masterLog.WaitForLines([r"The UGC server stopped, starting it again", r"does not serve icons", r"The UGC server serves icons"], 25)
	for pattern, found in lines.items():
		Check(found, f"master log: {pattern}")
	if not newPid:
		return

	Section("Supervise: UgcServer frozen (plan 13)")
	# Let it settle so its heartbeat is fresh
	time.sleep(3)
	masterLog = LogWatcher(buildDir / "logs" / "MasterServer")
	os.kill(newPid, signal.SIGSTOP)
	start = time.monotonic()
	try:
		replacement = WaitFor(lambda: (pid := UgcServerPid(buildDir, masterPid)) and pid != newPid and pid, 20, 0.25)
		replaceSeconds = time.monotonic() - start
		Check(bool(replacement) and 9 <= replaceSeconds <= 14, "replaced after ~10 s", f"pid {replacement} after {replaceSeconds:.1f} s")
		Check(WaitFor(lambda: not IsRunning(newPid), 5), "frozen one killed and reaped")
	finally:
		# Never leave a process of ours stopped
		if IsRunning(newPid):
			os.kill(newPid, signal.SIGCONT)
	Check(WaitFor(lambda: IsServing(host, port), 15, 0.25), "serves again")
	lines = masterLog.WaitForLines([r"does not serve icons", r"did not respond for 10 seconds, starting it again", r"The UGC server serves icons"], 25)
	for pattern, found in lines.items():
		Check(found, f"master log: {pattern}")
	text = masterLog.Text()
	down = text.find("does not serve icons")
	hung = text.find("did not respond for")
	Check(0 <= down < hung, "worlds told down before the restart (~3 s, then 10 s)")


def PhaseSecond(ctx):
	buildDir = ctx.buildDir
	Section("Second UgcServer on the same port (plan 21)")
	masterPid = FindMaster(buildDir)
	runningPid = UgcServerPid(buildDir, masterPid) if masterPid else None
	if not runningPid or not IsServing(ctx.host, ctx.port):
		Skip("second instance", "needs the master's UgcServer serving the port")
		return
	masterLog = LogWatcher(buildDir / "logs" / "MasterServer")
	start = time.monotonic()
	process = subprocess.Popen([str(buildDir / "UgcServer")], cwd=buildDir, env=g_Env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
	try:
		code = process.wait(timeout=40)
	except subprocess.TimeoutExpired:
		process.kill()
		process.wait()
		code = None
	seconds = time.monotonic() - start
	Check(code not in (None, 0), "it exits with a failure", f"exit code {code}")
	Check(8 <= seconds <= 25, "after its ~10 tries", f"{seconds:.1f} s")
	Check(UgcServerPid(buildDir, masterPid) == runningPid and IsServing(ctx.host, ctx.port), "the master's one is untouched and serving")
	time.sleep(16)
	Check("The UGC server" not in masterLog.Text(), "master noticed nothing", masterLog.Text()[-300:])


def PhaseUnit(ctx):
	Section("Unit tests")
	if not shutil.which("ctest") or not (ctx.buildDir / "CTestTestfile.cmake").exists():
		Skip("unit", "no ctest or no CTestTestfile.cmake in the build folder")
		return
	result = subprocess.run(["ctest", "--output-on-failure", "-R", "Ugc|TokenBucket|ModularBuildId"], cwd=ctx.buildDir,
		capture_output=True, text=True, timeout=600)
	summary = [line for line in result.stdout.splitlines() if "tests passed" in line or "Total Test" in line]
	ran = re.search(r"out of (\d+)", result.stdout)
	Check(result.returncode == 0 and ran and int(ran.group(1)) > 0, "ctest -R Ugc|TokenBucket|ModularBuildId",
		" / ".join(summary) or result.stdout[-500:])


def PhaseShutdown(ctx):
	buildDir = ctx.buildDir
	Section("Master shutdown leaves nothing running (plan 20)")
	masterPid = FindMaster(buildDir)
	if not masterPid:
		Skip("shutdown", "no running master")
		return
	os.kill(masterPid, signal.SIGINT)
	Check(WaitFor(lambda: not IsRunning(masterPid), 120, 0.5), "master exits")
	leftovers = {}

	def Leftovers():
		leftovers.clear()
		for name in ("UgcServer", "WorldServer", "ChatServer", "AuthServer", "MasterServer"):
			pids = [pid for pid in ProcessesOf(buildDir / name) if IsRunning(pid)]
			if pids:
				leftovers[name] = pids
		return not leftovers

	Check(WaitFor(Leftovers, 30, 0.5), "no server of this build left running", repr(leftovers))
	Check(not IsServing(ctx.host, ctx.port), "nothing listens on the UGC port")


# ---------------------------------------------------------------------------------------------------------------------

PHASES = {
	"http": PhaseHttp,
	"limits": PhaseLimits,
	"supervise": PhaseSupervise,
	"second": PhaseSecond,
	"unit": PhaseUnit,
	"shutdown": PhaseShutdown,
}


class Context:
	pass


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("phases", nargs="*", default=["http", "unit"], help=f"any of {', '.join(PHASES)}, or all (all but shutdown)")
	parser.add_argument("--build", default=str(Path(__file__).resolve().parents[2] / "build"), help="the build folder the servers run from")
	parser.add_argument("--host", default=None, help="UgcServer address, default ugc_http_ip (127.0.0.1 for 0.0.0.0)")
	parser.add_argument("--port", type=int, default=None, help="UgcServer port, default ugc_http_port")
	args = parser.parse_args()

	phases = []
	for phase in args.phases:
		if phase == "all":
			phases += ["unit", "http", "second", "limits", "supervise"]
		elif phase in PHASES:
			phases.append(phase)
		else:
			parser.error(f"unknown phase {phase}")

	ctx = Context()
	ctx.buildDir = Path(args.build).resolve()
	if sys.platform.startswith("linux") and (masterPid := FindMaster(ctx.buildDir)):
		try:
			masterEnv = (Path("/proc") / str(masterPid) / "environ").read_bytes().split(b"\0")
			g_Env.clear()
			g_Env.update(entry.decode(errors="replace").split("=", 1) for entry in masterEnv if b"=" in entry)
			g_Env.update(os.environ)
		except OSError:
			pass
	ugcConfig = Config(ctx.buildDir, "ugcconfig.ini")
	ip = ugcConfig.Get("ugc_http_ip", "0.0.0.0")
	ctx.host = args.host or ("127.0.0.1" if ip in ("0.0.0.0", "") else ip)
	ctx.port = args.port or int(ugcConfig.Get("ugc_http_port", "2008"))
	outputDir = Path(ugcConfig.Get("ugc_output_dir", "ugc"))
	ctx.outputDir = outputDir if outputDir.is_absolute() else ctx.buildDir / outputDir
	ctx.db = Db(ugcConfig, ctx.buildDir)
	print(f"build {ctx.buildDir}, config {ugcConfig.configDir}, UgcServer {ctx.host}:{ctx.port}, icons in {ctx.outputDir}, database {ctx.db.type}")
	if ctx.port == 0:
		print("ugc_http_port is 0: the UgcServer serves nothing")
		return 1

	if any(phase in ("supervise", "second", "shutdown") for phase in phases) and not sys.platform.startswith("linux"):
		print("supervise, second and shutdown read /proc, run them on Linux or WSL")
		phases = [phase for phase in phases if phase not in ("supervise", "second", "shutdown")]

	for phase in dict.fromkeys(phases):
		try:
			PHASES[phase](ctx)
		except Exception as error:
			Check(False, f"{phase} phase ran to the end", repr(error))

	print(f"\n{g_Passed} passed, {len(g_Failed)} failed, {len(g_Skipped)} skipped")
	for name in g_Failed:
		print(f"  failed: {name}")
	return 1 if g_Failed else 0


if __name__ == "__main__":
	sys.exit(main())
