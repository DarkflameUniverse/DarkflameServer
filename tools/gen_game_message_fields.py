#!/usr/bin/env python3
"""
Writes the member lists the capture viewer shows packets with, from the packet structs themselves:

  dGame/dGameMessages/GameMessageFields.inc   from dGame/dGameMessages/*Messages.h (game messages, NetGameMsg)
  dNet/PacketFields.inc                       from dNet/*Packets.h (LU packets, LUBitStream)

For every struct: its members by name, in declaration order (what is shown after the struct's own Deserialize read
the packet); for every wire struct: its message ID, direction and whether it can be read. The lists come from the
struct definitions, so a member added to a struct shows up in the viewer, and the build fails if a member's type has
no ToJson overload (GameMessageDecoder.cpp, PacketDecoder.cpp). Members that hold secrets are never listed.

It also writes the Lua engine's message glue from dScripts/Lua/LuaMessages.json (which names, per message the original
scripts use, the struct and the struct member of each Lua key):

  dScripts/Lua/LuaMessageGlue.inc             push/read functions per message, the callback and method tables

A key naming a member the struct doesn't have is an error; a member type with no Lua::Glue overload fails the build.

  gen_game_message_fields.py            rewrite the files
  gen_game_message_fields.py --check    exit 1 if a file is out of date (the PacketFieldsUpToDate test)
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

NAMESPACE = re.compile(r"^\s*namespace\s+(\w+)\s*\{")
STRUCT = re.compile(r"^(\s*)struct\s+(\w+)\s*(?:final\s*)?(?::\s*public\s+(\w+))?\s*\{")
MEMBER = re.compile(r"^\s*((?:const\s+)?[\w:]+(?:<.*>)?\s*\*?)\s+(\w+)\s*(?:\{.*\}|=.*)?;\s*$")
SERVICES = {"Auth": "AUTH", "Chat": "CHAT", "Client": "CLIENT", "Master": "MASTER", "Server": "COMMON", "World": "WORLD"}
SKIP_TYPES = ("static", "using", "friend", "return", "virtual", "typedef", "enum", "constexpr", "inline")
# Never shown, even blanked
SECRETS = {"password", "sessionKey", "userKey", "cdnKey", "passwordHash"}
# Set by the server, not read from the wire
NOT_WIRE = {"sysAddr"}
# Have their own ToJson (private members)
SKIP_STRUCTS = {"LWOZONEID"}


def strip_comment(line):
	line = re.sub(r"/\*.*?\*/", "", line)
	return line.split("//", 1)[0]


def parse(path):
	structs = []
	stack = []  # (kind, value, depth): kind "ns" or "struct"
	depth = 0
	in_block_comment = False
	for raw in path.read_text().splitlines():
		line = raw
		if in_block_comment:
			if "*/" not in line:
				continue
			line = line.split("*/", 1)[1]
			in_block_comment = False
		line = strip_comment(line)
		if "/*" in line:
			line = line.split("/*", 1)[0]
			in_block_comment = True
		namespaces = [v for k, v, _ in stack if k == "ns"]
		parents = [v for k, v, _ in stack if k == "struct"]
		if (n := NAMESPACE.match(line)) and not parents:
			depth += line.count("{") - line.count("}")
			stack.append(("ns", n.group(1), depth))
			continue
		m = STRUCT.match(line)
		if m and not line.rstrip().endswith(";"):
			name = m.group(2)
			qualified = "::".join(namespaces + [p["short"] for p in parents] + [name])
			s = {"name": qualified, "short": "::".join([p["short"] for p in parents] + [name]), "base": m.group(3),
				 "members": [], "types": [], "pointers": [], "id": None, "enum": None, "handle": False, "deserialize": False, "file": path.name}
			structs.append(s)
			depth += line.count("{") - line.count("}")
			stack.append(("struct", s, depth))
			continue
		current = parents[-1] if parents else None
		if current is not None and stack[-1][0] == "struct" and depth == stack[-1][2]:
			own = current["short"].split("::")[-1]
			if (mid := re.search(rf"\b{own}\s*\(\s*\)\s*:.*MessageType::(\w+)::(\w+)", line)):
				current["enum"], current["id"] = mid.group(1), mid.group(2)
			if re.search(r"\bvoid\s+Handle\s*\(", line):
				current["handle"] = True
			if re.search(r"\bbool\s+Deserialize\s*\(", line):
				current["deserialize"] = True
			mm = MEMBER.match(line)
			if mm and "(" not in line.split("{")[0].split("=")[0] and ")" not in line:
				typ, name = mm.group(1).strip(), mm.group(2)
				if typ.split()[0] not in SKIP_TYPES and not typ.endswith("*"):
					current["members"].append(name)
					current["types"].append(typ)
				elif typ.split()[0] not in SKIP_TYPES:
					current["pointers"].append(name)
		depth += line.count("{") - line.count("}")
		while stack and depth < stack[-1][2]:
			stack.pop()
	return structs


def reachable(structs, wire):
	"""The wire structs, their bases and the structs their members hold: the only ones shown"""
	by_short = {}
	for s in structs:
		by_short.setdefault(s["name"].split("::")[-1], []).append(s)
	keep, todo = [], list(wire)
	while todo:
		s = todo.pop()
		if s in keep:
			continue
		keep.append(s)
		words = re.findall(r"\w+", " ".join(s["types"])) + [s["base"] or ""]
		for word in words:
			todo += by_short.get(word, [])
	return [s for s in structs if s in keep]


def member_lines(structs):
	known = {s["name"].split("::")[-1]: s["name"] for s in structs}
	lines = ["// Every struct's members, in declaration order (a base struct's first)"]
	for s in structs:
		lines.append(f"json ToJson(const {s['name']}& m);")
	lines.append("")
	for s in structs:
		lines.append(f"json ToJson(const {s['name']}& m) {{")
		base = known.get(s["base"] or "")
		lines.append(f"\tjson j = ToJson(static_cast<const {base}&>(m));" if base else "\tjson j = json::object();")
		for member in s["members"]:
			if member in SECRETS or member in NOT_WIRE:
				continue
			lines.append(f"\tj[\"{member}\"] = ToJson(m.{member});")
		lines.append("\treturn j;")
		lines.append("}")
	lines.append("")
	return lines


def game_messages():
	directory = ROOT / "dGame" / "dGameMessages"
	structs = []
	for path in sorted(directory.glob("*Messages.h")):
		if path.name == "GameMessages.h":
			continue
		structs += [s for s in parse(path) if s["base"] != "GameMsg"]
	# Constructors defined in the .cpp
	for s in structs:
		source = directory / s["file"].replace(".h", ".cpp")
		if s["base"] == "NetGameMsg" and not s["id"] and source.exists():
			own = s["short"].split("::")[-1]
			if (mid := re.search(rf"\b{own}::{own}\s*\(\s*\)\s*:\s*NetGameMsg\(\s*MessageType::Game::(\w+)", source.read_text())):
				s["enum"], s["id"] = "Game", mid.group(1)
	# A game message has no Handle: the dispatcher's whitelist (g_MessageHandlers) lists the ones a client sends, Receive<Msg>() for
	# the ones the target's components handle, ReadAndDrop<Msg>() for the ones read and dropped
	table = pathlib.Path(__file__).resolve().parent.parent / "dGame" / "dGameMessages" / "GameMessageHandler.cpp"
	received = set(re.findall(r"(?:Receive|ReadAndDrop)<\s*(?:GameMessages::)?(\w+)", table.read_text())) if table.exists() else set()
	for s in structs:
		if s["short"] in received:
			s["handle"] = True
	wire = [s for s in structs if s["enum"] == "Game" and s["id"]]
	lines = member_lines(reachable(structs, wire))
	lines.append("// Wire messages: (ID, direction, reader). A struct in the dispatcher's whitelist is what the server reads from a client.")
	lines.append("// Structs with members but no Deserialize can't be read.")
	lines.append("const std::vector<Entry>& Entries() {")
	lines.append("\tstatic const std::vector<Entry> entries{")
	for s in wire:
		direction = "eDirection::TO_SERVER" if s["handle"] else "eDirection::TO_CLIENT"
		readable = s["deserialize"] or not s["members"]
		reader = f"&ReadWith<{s['name']}>" if readable else "nullptr"
		lines.append(f"\t\t{{ MessageType::Game::{s['id']}, {direction}, \"{s['short']}\", {reader} }},")
	lines.append("\t};")
	lines.append("\treturn entries;")
	lines.append("}")
	unreadable = [s["name"] for s in wire if s["members"] and not s["deserialize"]]
	return directory / "GameMessageFields.inc", lines, f"{len(wire)} game messages, unreadable: {unreadable}"


def packets():
	directory = ROOT / "dNet"
	structs = []
	for path in sorted(directory.glob("*Packets.h")) + [directory / "WorldRoutePacket.h"] + sorted((directory / "master").glob("*.h")) + [ROOT / "dNet" / "PositionUpdate.h"] + [ROOT / "dCommon" / name for name in ("Profiler.h", "TrafficStats.h", "ZoneFileLog.h", "dEnums/dCommonVars.h")]:
		structs += [s for s in parse(path) if s["name"] not in SKIP_STRUCTS]
	wire = [s for s in structs if s["enum"] in SERVICES and s["id"]]
	lines = member_lines(reachable(structs, wire))
	lines.append("// Wire packets: (service, ID, struct, reader). An ID can have more than one struct (one per direction):")
	lines.append("// the first that reads the whole packet is shown.")
	lines.append("const std::vector<Entry>& Entries() {")
	lines.append("\tstatic const std::vector<Entry> entries{")
	for s in wire:
		enum, service = s["enum"], SERVICES[s["enum"]]
		readable = s["deserialize"] or not s["members"]
		reader = f"&ReadWith<{s['name']}>" if readable else "nullptr"
		lines.append(f"\t\t{{ ServiceType::{service}, static_cast<uint32_t>(MessageType::{enum}::{s['id']}), \"{s['short']}\", {s['handle'] and 'true' or 'false'}, {reader} }},")
	lines.append("\t};")
	lines.append("\treturn entries;")
	lines.append("}")
	unreadable = [s["name"] for s in wire if s["members"] and not s["deserialize"]]
	return directory / "PacketFields.inc", lines, f"{len(wire)} packets, unreadable: {unreadable}"


def lua_glue():
	"""The Lua engine's message glue (dScripts/Lua/LuaMessages.json -> LuaMessageGlue.inc)"""
	spec = json.loads((ROOT / "dScripts" / "Lua" / "LuaMessages.json").read_text())
	directory = ROOT / "dGame" / "dGameMessages"
	structs = {}
	for path in sorted(directory.glob("*Messages.h")):
		for st in parse(path):
			structs.setdefault(st["short"], st)

	def all_members(st):
		members = list(st["members"]) + list(st["pointers"])
		base = structs.get(st["base"] or "")
		return (all_members(base) if base else []) + members

	headers = sorted({structs[m["struct"]]["file"] for m in spec["messages"] if m["struct"] in structs})
	lines = [f"#include \"{h}\"" for h in headers] + ["", "// Per message: its table as a callback hears it, and its send from obj:<Name>{...}", "namespace {"]
	callbacks, methods = [], []
	for msg in spec["messages"]:
		name, short = msg["lua"], msg["struct"]
		st = structs.get(short)
		if st is None:
			raise SystemExit(f"LuaMessages.json: {name}: no struct GameMessages::{short}")
		members = all_members(st) + ["target"]
		keys = msg.get("keys", {})
		for key, field in keys.items():
			if not field.get("event") and field["member"].split(".")[0] not in members:
				raise SystemExit(f"LuaMessages.json: {name}.{key}: GameMessages::{short} has no member {field['member']}")
		qualified = f"GameMessages::{short}"
		if msg.get("callback"):
			lines.append(f"\tvoid Push{name}(lua_State* L, const GameMessages::GameMsg& base) {{")
			if st["base"] == "NetGameMsg":
				# A wire message reaches handlers wrapped in its NetGameMsgEvent
				lines.append(f"\t\tconst auto& e = static_cast<const GameMessages::NetGameMsgEvent<{qualified}>&>(base);")
				lines.append("\t\tconst auto& m = e.msg;")
				lines.append("\t\t(void)e;")
			else:
				lines.append(f"\t\tconst auto& m = static_cast<const {qualified}&>(base);")
			lines.append(f"\t\tlua_createtable(L, 0, {len(keys)});")
			for key, field in keys.items():
				push = "PushObject" if field.get("object") else "Push"
				# "if": a C++ condition on m; the key is left out of the table unless it holds
				indent = "\t\t\t" if field.get("if") else "\t\t"
				if field.get("if"):
					lines.append(f"\t\tif ({field['if']}) {{")
				# "event": the key is the event's (the wire message's NetGameMsgEvent, e.g. its sender), not the message's
				source = "e" if field.get("event") else "m"
				value = f"{source}.{field['member']}"
				# "name": an enum the script compares by name ("ENDED"), not by number
				if field.get("name") == "upper":
					# "upper": the enum's name in capitals ("AGGRO"), as the client's own enum names read
					value = f"UpperName(magic_enum::enum_name({value}))"
				elif field.get("name"):
					value = f"std::string(magic_enum::enum_name({value}))"
				lines.append(f"{indent}Lua::Glue::{push}(L, {value});")
				lines.append(f"{indent}lua_setfield(L, -2, \"{key}\");")
				if field.get("if"):
					lines.append("\t\t}")
			lines.append("\t}")
			answer = ""
			if msg.get("get") and st["base"] != "NetGameMsg":
				# A request the script answers: the table its callback returns fills the message
				lines.append(f"\tvoid Answer{name}(lua_State* L, int32_t table, GameMessages::GameMsg& base) {{")
				lines.append(f"\t\tauto& m = static_cast<{qualified}&>(base);")
				for key, field in keys.items():
					read = "ReadObject" if field.get("object") else "Read"
					lines.append(f"\t\tLua::Glue::{read}(L, table, \"{key}\", m.{field['member']});")
				lines.append("\t}")
				answer = f", &Answer{name}"
			callbacks.append(f"\t\t{{ MessageType::Game::{st['id'] or ''}, \"on{name}\", &Push{name}{answer} }},")
		if msg.get("send"):
			lines.append(f"\tvoid Read{name}(lua_State* L, int32_t table, {qualified}& m) {{")
			# "default": a C++ value the key takes when the script leaves it out (the client's default, where the
			# struct's own differs)
			for key, field in keys.items():
				if "default" in field:
					lines.append(f"\t\tm.{field['member']} = {field['default']};")
			for key, field in keys.items():
				read = "ReadObject" if field.get("object") else "Read"
				lines.append(f"\t\tLua::Glue::{read}(L, table, \"{key}\", m.{field['member']});")
			lines.append("\t}")
			lines.append(f"\tint Send{name}(lua_State* L) {{")
			lines.append(f"\t\t{qualified} m;")
			route = {"broadcast": "BROADCAST", "owner": "OWNER", "server": "SERVER"}[msg.get("route", "broadcast")]
			server = f", &Lua::Messages::{msg['server']}" if msg.get("server") else ""
			# "thenSend": after the server function, the message still goes out as its route says
			if msg.get("thenSend"):
				server += ", true"
			lines.append(f"\t\treturn Lua::Messages::SendFromLua(L, m, &Read{name}, Lua::Messages::Route::{route}{server});")
			lines.append("\t}")
			methods.append(f"\t\t{{ \"{name}\", &Send{name} }},")
		if msg.get("get"):
			lines.append(f"\tint Request{name}(lua_State* L) {{")
			lines.append(f"\t\t{qualified} m;")
			lines.append("\t\tint64_t target = 0;")
			lines.append("\t\tif (!Lua::Messages::ReadTarget(L, target)) return 0;")
			lines.append("\t\tm.target = target;")
			lines.append("\t\tif (lua_istable(L, 2)) {")
			for key, field in keys.items():
				if field.get("out"):
					continue
				read = "ReadObject" if field.get("object") else "Read"
				lines.append(f"\t\t\tLua::Glue::{read}(L, 2, \"{key}\", m.{field['member']});")
			lines.append("\t\t}")
			lines.append("\t\tLua::Messages::SendGet(m);")
			lines.append(f"\t\tlua_createtable(L, 0, {len(keys)});")
			for key, field in keys.items():
				push = "PushObject" if field.get("object") else "Push"
				lines.append(f"\t\tLua::Glue::{push}(L, m.{field['member']});")
				lines.append(f"\t\tlua_setfield(L, -2, \"{key}\");")
			lines.append("\t\treturn 1;")
			lines.append("\t}")
			methods.append(f"\t\t{{ \"{name}\", &Request{name} }},")
		if not st["id"] and msg.get("callback"):
			raise SystemExit(f"LuaMessages.json: {name}: GameMessages::{short} has no message ID")
	lines.append("}")
	lines.append("")
	lines.append("const std::vector<Lua::Messages::Callback>& Lua::Messages::GetCallbacks() {")
	lines.append("\tstatic const std::vector<Callback> callbacks{")
	lines += callbacks
	lines.append("\t};")
	lines.append("\treturn callbacks;")
	lines.append("}")
	lines.append("")
	lines.append("const std::vector<Lua::Messages::Method>& Lua::Messages::GetMethods() {")
	lines.append("\tstatic const std::vector<Method> methods{")
	lines += methods
	lines.append("\t};")
	lines.append("\treturn methods;")
	lines.append("}")
	return ROOT / "dScripts" / "Lua" / "LuaMessageGlue.inc", lines, f"{len(callbacks)} callbacks, {len(methods)} methods"


def main():
	status = 0
	for out, lines, summary in (game_messages(), packets(), lua_glue()):
		header = [
			"// Generated by tools/gen_game_message_fields.py from the packet structs. Do not edit: run the script.",
			"",
		]
		text = "\n".join(header + lines) + "\n"
		if "--check" in sys.argv:
			if not out.exists() or out.read_text() != text:
				print(f"{out.relative_to(ROOT)} is out of date: run tools/gen_game_message_fields.py", file=sys.stderr)
				status = 1
			continue
		out.write_text(text)
		print(f"{out.relative_to(ROOT)}: {summary}")
	return status


if __name__ == "__main__":
	sys.exit(main())
