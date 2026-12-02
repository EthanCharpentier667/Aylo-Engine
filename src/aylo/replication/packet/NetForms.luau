local forms = engine.forms

engine.net = {}

local types = { bool = true, u8 = true, u16 = true, u32 = true, i32 = true, f32 = true, string = true }
local schemas = {}

-- Packets declared natively (PacketRegistry::declare in C++) have no engine.net.packet call: read their fields from the
-- engine once, so scripts can send and receive them too.
if engine.hasCall("aylo.net.listPackets") then
	local listed = forms.call("engine.net", "aylo.net.listPackets", { prefix = "" })
	for line in string.gmatch(listed, "[^\n]+") do
		local name, rest = string.match(line, "^(%S+)(.*)$")
		local list = {}
		for fieldName, fieldType in string.gmatch(rest, "(%S+):(%S+)") do
			table.insert(list, { name = fieldName, type = fieldType })
		end
		schemas[name] = list
	end
end

-- engine.net.packet(name, { direction = "toServer" | "toClients", channel = "reliable" | "unreliable", fields = { { name,
-- type, maxLength? }, ... } }): declares a packet, on both sides, while the scripts load. Returns its name.
forms.describe("engine.net.packet", "(name: string, spec: Fields) -> ()")
engine.net.packet = function(...)
	local form = "engine.net.packet"
	forms.arguments(form, 2, ...)
	local name, given = ...
	if type(name) ~= "string" then
		forms.fail(form, "expected the packet's name first")
	end
	local spec = forms.table(form, given, { "direction", "channel", "fields" })
	local direction = forms.string(form, spec, "direction")
	local channel = forms.string(form, spec, "channel") or "reliable"
	if type(spec.fields) ~= "table" then
		forms.fail(form, "expected 'fields', a list of { name, type }")
	end
	-- ipairs would skip a hole or a named key and leave the field out on both sides: count every key instead.
	local count, maxKey = 0, 0
	for key in pairs(spec.fields) do
		if type(key) ~= "number" or key < 1 or key ~= math.floor(key) then
			forms.fail(form, "'fields' of '" .. name .. "' must be a plain list, found the key " .. tostring(key))
		end
		count += 1
		maxKey = math.max(maxKey, key)
	end
	-- #t is any border of a table with holes, so compare with the largest key instead.
	if count ~= maxKey then
		forms.fail(form, "'fields' of '" .. name .. "' must be a list without holes")
	end
	local lines, list = {}, {}
	for index, field in ipairs(spec.fields) do
		local fieldName, fieldType, maxLength = field.name or field[1], field.type or field[2], field.maxLength or field[3]
		if type(fieldName) ~= "string" or not types[fieldType] then
			forms.fail(form, "field " .. index .. " of '" .. name .. "' needs a name and a type (bool, u8, u16, u32, i32, f32, string)")
		end
		-- The engine reads `name:type[:maxLength]` lines: a name with a ':' or a newline would be read as other fields.
		if not string.match(fieldName, "^[%a_][%w_]*$") then
			forms.fail(form, "invalid field name '" .. fieldName .. "' (letters, digits and '_', not starting with a digit)")
		end
		if maxLength ~= nil and (fieldType ~= "string" or type(maxLength) ~= "number") then
			forms.fail(form, "only a string has a numeric maxLength ('" .. fieldName .. "')")
		end
		if maxLength ~= nil and (maxLength ~= math.floor(maxLength) or maxLength < 1 or maxLength > 65535) then
			forms.fail(form, "maxLength of '" .. fieldName .. "' must be a whole number of bytes, from 1 to 65535")
		end
		table.insert(lines, fieldName .. ":" .. fieldType .. (maxLength and (":" .. string.format("%d", maxLength)) or ""))
		table.insert(list, { name = fieldName, type = fieldType })
	end
	forms.call(form, "aylo.net.declarePacket", {
		name = name,
		direction = direction,
		channel = channel,
		fields = table.concat(lines, "\n"),
	})
	schemas[name] = list
	return name
end

-- Writes a table as the text the engine reads: for each field in order, `<size>:<bytes>`. The engine checks every
-- value again (ranges, lengths), so this only has to be well formed.
local function encode(form, name, values)
	local schema = schemas[name]
	if schema == nil then
		forms.fail(form, "unknown packet '" .. tostring(name) .. "' (declare it with engine.net.packet)")
	end
	if type(values) ~= "table" then
		forms.fail(form, "expected a table of values for '" .. name .. "'")
	end
	local parts = {}
	for _, field in ipairs(schema) do
		local value = values[field.name]
		local text
		if field.type == "string" then
			if type(value) ~= "string" then
				forms.fail(form, "'" .. name .. "." .. field.name .. "' must be a string")
			end
			text = value
		elseif field.type == "bool" then
			if type(value) ~= "boolean" then
				forms.fail(form, "'" .. name .. "." .. field.name .. "' must be a boolean")
			end
			text = value and "1" or "0"
		else
			if type(value) ~= "number" then
				forms.fail(form, "'" .. name .. "." .. field.name .. "' must be a number")
			end
			text = string.format("%.17g", value)
		end
		table.insert(parts, #text .. ":" .. text)
	end
	return table.concat(parts)
end

-- Reads what encode() writes (a received packet's `values`) back into a table.
local function decode(name, text)
	local schema = schemas[name]
	local result, position = {}, 1
	for _, field in ipairs(schema) do
		local colon = string.find(text, ":", position, true)
		local size = tonumber(string.sub(text, position, colon - 1))
		local raw = string.sub(text, colon + 1, colon + size)
		position = colon + size + 1
		if field.type == "string" then
			result[field.name] = raw
		elseif field.type == "bool" then
			result[field.name] = raw == "1"
		else
			result[field.name] = tonumber(raw)
		end
	end
	return result
end

-- engine.net.sendToServer(ctx, name, values): a client sends a `toServer` packet. `ctx` is a system's, which lists
-- "aylo.net.sendToServer" under `calls`. Returns whether it was sent.
forms.describe("engine.net.sendToServer", "(ctx: CtxLike, name: string, values: Fields?) -> boolean")
engine.net.sendToServer = function(ctx, name, values)
	local form = "engine.net.sendToServer"
	ctx = forms.context(form, ctx)
	local ok, result = pcall(ctx.call, "aylo.net.sendToServer", { name = name, values = encode(form, name, values) })
	if not ok then
		forms.fail(form, tostring(result))
	end
	return result == true
end

-- engine.net.sendToClients(ctx, name, values, client?): the server sends a `toClients` packet to every client, or to
-- `client`. `ctx` lists "aylo.net.sendToClients" under `calls`.
forms.describe("engine.net.sendToClients", "(ctx: CtxLike, name: string, values: Fields?, client: number?) -> boolean")
engine.net.sendToClients = function(ctx, name, values, client)
	local form = "engine.net.sendToClients"
	ctx = forms.context(form, ctx)
	local ok, result = pcall(ctx.call, "aylo.net.sendToClients", {
		name = name,
		client = client or 0,
		values = encode(form, name, values),
	})
	if not ok then
		forms.fail(form, tostring(result))
	end
	return result == true
end

-- engine.net.received(ctx): the packets that arrived this frame, as a list of { name =, sender =, values = } where `values`
-- is a table of the packet's fields. The system lists `events = { read = { "net.PacketReceived" } }`. A packet this
-- script did not declare is skipped, and so is one travelling toward the other side (see ctx.side).
forms.describe("engine.net.received", "(ctx: CtxLike) -> { { name: string, sender: number, values: Fields } }")
engine.net.received = function(ctx)
	ctx = forms.context("engine.net.received", ctx)
	local list = {}
	-- A packet from the server has sender 0, one from a client has a client id. On the network a side only gets its own;
	-- in a standalone world both travel in one, so a system gets those toward its side (both: all of them).
	local side = ctx.side
	for packet in ctx.events.read("net.PacketReceived") do
		local toClient = packet.sender == 0
		local wanted = side == "both" or (side == "client") == toClient
		if wanted and schemas[packet.name] ~= nil then
			table.insert(list, { name = packet.name, sender = packet.sender, values = decode(packet.name, packet.values) })
		end
	end
	return list
end

-- engine.net.localClient(ctx) -> { connected, client, status, reason }: whether the server gave this client its id,
-- the id (as net.Owner carries it), where the connection stands ("idle", "connecting", "connected", "disconnected")
-- and why the last one ended ("" while none did). On a client, from a system (or a Behaviour's self) with
-- aylo.replication.localClient.
forms.describe("engine.net.localClient", "(ctx: CtxLike) -> R_aylo_replication_localClient")
engine.net.localClient = function(...)
	local form = "engine.net.localClient"
	forms.arguments(form, 1, ...)
	local ctx = forms.context(form, (...))
	return forms.callIn(form, ctx, "aylo.replication.localClient", {})
end

-- engine.net.connect(ctx, { host?, port? }): starts a new connection, leaving the current one and dropping what it left.
-- Without host or port, the settings' (or the last connect's). From a client system with aylo.replication.connect; a
-- standalone run has its server already, and the call does nothing.
forms.describe("engine.net.connect", "(ctx: CtxLike, server: { host: string?, port: number? }?) -> ()")
engine.net.connect = function(...)
	local form = "engine.net.connect"
	forms.arguments(form, 2, ...)
	local ctx, server = ...
	ctx = forms.context(form, ctx)
	server = server or {}
	forms.options(form, server, { "host", "port" })
	local host = forms.string(form, server, "host") or ""
	local port = forms.count(form, server, "port") or 0
	forms.callIn(form, ctx, "aylo.replication.connect", { host = host, port = port })
end

-- engine.net.disconnect(ctx): leaves the server politely; the server tells the game at once. From a client system with
-- aylo.replication.disconnect.
forms.describe("engine.net.disconnect", "(ctx: CtxLike) -> ()")
engine.net.disconnect = function(...)
	local form = "engine.net.disconnect"
	forms.arguments(form, 1, ...)
	local ctx = forms.context(form, (...))
	forms.callIn(form, ctx, "aylo.replication.disconnect", {})
end
