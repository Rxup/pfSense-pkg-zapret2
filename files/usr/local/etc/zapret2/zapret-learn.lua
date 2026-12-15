-- Remember the strategy circular picked for each hostname or IP.
-- A bare address is the key when the connection has no domain name,
-- the same way the orchestrator tracks an UNKNOWN host.
-- Local, loopback and link-local addresses are not stored.
-- Loaded after zapret-auto.lua. The file survives a dvtws2 restart.
-- dvtws2 drops privileges before Lua init, so the state directory
-- must be writable by that uid (zapret2_prepare_learn_state).
--
-- Every connection is appended to the same file as the LUA INIT lines.
-- dvtws2 closes its own stdout after --daemon, so DLOG from a live
-- connection never reaches that file. learned.txt only stores a settled strategy.
--
-- pfSense only diverts outbound packets. A TLS handshake alone moves the client
-- ACK by a few KB before any page or video byte. Counting that as success and
-- then leaving the flow hides a later stall, so a broken strategy stays known.
-- Success is further ACK growth after the client has sent its request, or a
-- large transfer. An outbound RST before that, or a retransmitted payload, is
-- a failure. UDP still ignores the "many out, no in" false failure.
-- A new host starts at the strategy number saved for the most hosts in
-- that channel. A tie uses the lower number. circular() keeps a number
-- that is already set and only falls back to strategy 1 when the record
-- has none.

local Z2_PATH = z2_learn_path or "/usr/local/etc/zapret2/state/learned.txt"
local Z2_MAIN_LOG = "/var/log/zapret2.log"
local Z2_MAX = 2000
-- Outbound UDP packets before a strategy counts as a success without replies.
local Z2_UDP_OK = 8

local function z2_clamp(value, default)
	local n = tonumber(value)
	if not n then
		return default
	end
	n = math.floor(n)
	if n < 1 then
		return 1
	end
	if n > 20 then
		return 20
	end
	return n
end

-- Defaults match the orchestra program: lock after 3 successes, unlock after 3 failures.
local Z2_LOCK_OK = z2_clamp(z2_lock_successes, 3)
local Z2_UNLOCK_FAILS = z2_clamp(z2_unlock_fails, 3)
local Z2_STRICT = z2_strict ~= false
local Z2_DISCORD_NOTE = z2_discord_restart ~= false
local Z2_DISCORD_FAILS = z2_clamp(z2_discord_fails, 3)
local z2_discord_bad = 0

local z2_learned = {}
local z2_count = 0
local z2_write_error = false
local z2_recent = {}
local z2_known_said = {}
-- Last strategy number already printed for this host. Stops a chatty probe
-- that never reaches the lock threshold from logging once per connection.
local z2_trace_said = {}

-- Unsigned distance a-b on the TCP sequence clock.
local function z2_u32_diff(a, b)
	a = tonumber(a) or 0
	b = tonumber(b) or 0
	if type(u32add) == "function" and type(bitand) == "function" then
		return bitand(u32add(a, -b), 0xFFFFFFFF)
	end
	local d = a - b
	if d < 0 then
		d = d + 4294967296
	end
	return d
end

-- First client ACK, then the ACK on the packet that carries a request after the
-- server has already sent something (the handshake). Body ACKs are measured
-- from that second value, so the certificate flight is not a success.
local function z2_note_tcp(desync, crec)
	if crec.z2_ack_req then
		return
	end
	local tcp = desync.dis and desync.dis.tcp
	if not tcp or not tcp.th_ack then
		return
	end
	local ack = tcp.th_ack
	if not crec.z2_t0 and os and os.time then
		crec.z2_t0 = os.time()
	end
	if not crec.z2_ack0 then
		crec.z2_ack0 = ack
		return
	end
	local payload = desync.dis.payload and #desync.dis.payload or 0
	if payload < 1 then
		return
	end
	if z2_u32_diff(ack, crec.z2_ack0) < 512 then
		return
	end
	crec.z2_ack_req = ack
end

-- Used by circular when inbound divert is unavailable (pfSense outbound-only).
function z2_failure_detector(desync, crec)
	if desync and desync.dis and desync.dis.udp then
		-- Stock detector treats "many out, no in" as failure. With only outbound
		-- divert that is every healthy UDP flow, so never count it.
		return false
	end
	local retransmitted = false
	if type(standard_failure_detector) == "function" then
		retransmitted = standard_failure_detector(desync, crec) and true or false
	end
	if desync and desync.outgoing and desync.dis and desync.dis.tcp and crec then
		z2_note_tcp(desync, crec)
		-- The browser aborts a stalled flow with RST. Inbound RST is never seen.
		-- A RST after a real reply, with no retransmission, is just the close.
		local flags = desync.dis.tcp.th_flags
		if flags and type(bitand) == "function" and type(TH_RST) == "number" and bitand(flags, TH_RST) ~= 0 then
			local ack = desync.dis.tcp.th_ack
			local got = (crec.z2_ack_req and ack) and z2_u32_diff(ack, crec.z2_ack_req) or 0
			local age = (os and os.time and crec.z2_t0) and (os.time() - crec.z2_t0) or 0
			-- A few KB then silence is the usual video cutoff. The client
			-- resets after a few seconds. A quick close of a finished reply is not.
			if got < 65536 and (age >= 3 or (crec.retrans or 0) >= 1 or got < 256) then
				return true
			end
		end
	end
	return retransmitted
end

function z2_success_detector(desync, crec)
	if not desync or not desync.outgoing or not crec then
		return false
	end
	local arg = type(standard_detector_defaults) == "function"
		and standard_detector_defaults(desync.arg or {})
		or { inseq = 2048 }
	local need_ack = tonumber(arg.inseq) or 2048
	if need_ack < 1 then
		need_ack = 2048
	end

	if desync.dis and desync.dis.tcp then
		z2_note_tcp(desync, crec)
		local ack = desync.dis.tcp.th_ack
		if not ack or not crec.z2_ack0 then
			return false
		end
		local flags = desync.dis.tcp.th_flags
		local fin = flags and type(bitand) == "function" and type(TH_FIN) == "number" and bitand(flags, TH_FIN) ~= 0
		-- Request was sent after the handshake. ~16 KB then a stall is not a
		-- success: the body has to keep going, or the client closes cleanly.
		if crec.z2_ack_req then
			local got = z2_u32_diff(ack, crec.z2_ack_req)
			if got >= 65536 then
				return true
			end
			if fin and got >= need_ack and (crec.retrans or 0) == 0 then
				return true
			end
			return false
		end
		return z2_u32_diff(ack, crec.z2_ack0) >= 65536
	end

	if desync.dis and desync.dis.udp then
		local pos_out = type(pos_get) == "function" and pos_get(desync, "n", false) or 0
		local need = tonumber(desync.arg and desync.arg.z2_udp_ok) or Z2_UDP_OK
		if need < 1 then
			need = Z2_UDP_OK
		end
		return pos_out >= need
	end

	return false
end

local function z2_err(msg)
	if io and io.stderr then
		io.stderr:write("zapret2-learn: " .. msg .. "\n")
	end
end

local function z2_log(msg)
	local text = "LUA: zapret2-learn: " .. msg
	if not io or not os or not os.date then
		z2_err(msg)
		return
	end
	local f, err = io.open(Z2_MAIN_LOG, "a")
	if not f then
		if not z2_write_error then
			z2_write_error = true
			z2_err("cannot write " .. Z2_MAIN_LOG .. ": " .. tostring(err))
		end
		return
	end
	z2_write_error = false
	f:write(os.date("[%Y-%m-%d %H:%M:%S] ") .. text .. "\n")
	f:close()
end

-- Same message at most once per interval when there is no connection to pin it to.
local function z2_log_once(key, msg, interval)
	local now = (os and os.time and os.time()) or 0
	local prev = z2_recent[key]
	if prev and (now - prev) < (interval or 15) then
		return
	end
	z2_recent[key] = now
	z2_log(msg)
end

local function z2_is_ip(host)
	if host:match("^%d+%.%d+%.%d+%.%d+$") then
		return true
	end
	return host:find(":", 1, true) ~= nil
end

-- True for LAN, loopback and link-local. Every other address, including
-- multicast such as 239.255.0.0, can be learned.
local function z2_private_ip(host)
	local a, b, c, d = host:match("^(%d+)%.(%d+)%.(%d+)%.(%d+)$")
	if a then
		a, b, c, d = tonumber(a), tonumber(b), tonumber(c), tonumber(d)
		if not a or not b or not c or not d or a > 255 or b > 255 or c > 255 or d > 255 then
			return true
		end
		if a == 0 or a == 10 or a == 127 then
			return true
		end
		if a == 169 and b == 254 then
			return true
		end
		if a == 172 and b >= 16 and b <= 31 then
			return true
		end
		if a == 192 and b == 168 then
			return true
		end
		return false
	end
	local h = host:lower()
	if h:find(":", 1, true) == nil or not h:match("^[%x:]+$") then
		return true
	end
	if h == "::1" or h == "0:0:0:0:0:0:0:1" then
		return true
	end
	if h:match("^fe[89ab]%x:") or h:match("^f[cd]%x%x:") then
		return true
	end
	return false
end

local function z2_valid(askey, host)
	if type(askey) ~= "string" or type(host) ~= "string" then
		return false
	end
	if not askey:match("^[%w_-]+$") then
		return false
	end
	if z2_is_ip(host) then
		return not z2_private_ip(host)
	end
	if #host < 1 or #host > 253 or not host:match("^[%w_.-]+$") then
		return false
	end
	return true
end

local function z2_flush()
	if not io then
		return false
	end
	local tmp = Z2_PATH .. ".tmp"
	local f, err = io.open(tmp, "w")
	if not f then
		if not z2_write_error then
			z2_write_error = true
			z2_log("cannot write " .. tmp .. ": " .. tostring(err))
		end
		return false
	end
	f:write("# zapret2 learned strategies: askey hostname strategy\n")
	for askey, hosts in pairs(z2_learned) do
		for host, n in pairs(hosts) do
			f:write(askey .. " " .. host .. " " .. tostring(n) .. "\n")
		end
	end
	f:close()
	local renamed, rerr = os.rename(tmp, Z2_PATH)
	if not renamed then
		if not z2_write_error then
			z2_write_error = true
			z2_log("cannot replace " .. Z2_PATH .. ": " .. tostring(rerr))
		end
		return false
	end
	z2_write_error = false
	return true
end

local function z2_load()
	if not io then
		z2_err("io library is missing, strategies stay in memory only")
		return
	end
	local f = io.open(Z2_PATH, "r")
	if not f then
		return
	end
	for line in f:lines() do
		local askey, host, num = line:match("^([%w_-]+)%s+([%w_.:%-]+)%s+(%d+)%s*$")
		local n = tonumber(num)
		if askey and z2_valid(askey, host) and n and n >= 1 and n <= 64 and z2_count < Z2_MAX then
			if not z2_learned[askey] then
				z2_learned[askey] = {}
			end
			if not z2_learned[askey][host] then
				z2_count = z2_count + 1
			end
			z2_learned[askey][host] = math.floor(n)
		end
	end
	f:close()
end

local function z2_ids(desync)
	if not desync or type(standard_hostkey) ~= "function" then
		return nil, nil
	end
	local hostkey = standard_hostkey(desync)
	local askey = (desync.arg and desync.arg.key and #desync.arg.key > 0) and desync.arg.key or desync.func_instance
	return askey, hostkey
end

local function z2_hrec(askey, hostkey)
	return autostate and autostate[askey] and autostate[askey][hostkey]
end

local function z2_crec(desync)
	return desync and desync.track and desync.track.lua_state and desync.track.lua_state.automate
end

-- Returns the strategy number already stored for this host, if any.
local function z2_seed(desync)
	local askey, hostkey = z2_ids(desync)
	if not z2_valid(askey, hostkey) then
		return nil
	end
	local saved = z2_learned[askey] and z2_learned[askey][hostkey]
	if not saved then
		return nil
	end
	autostate = autostate or {}
	autostate[askey] = autostate[askey] or {}
	if not autostate[askey][hostkey] then
		autostate[askey][hostkey] = { nstrategy = saved }
		z2_log("restored " .. askey .. " " .. hostkey .. " -> " .. tostring(saved))
	end
	return autostate[askey][hostkey].nstrategy
end

-- Most common saved strategy in this channel. Ties take the lower number.
-- An empty channel starts at 1, which is the head of the configured order.
local function z2_best(askey)
	local hosts = z2_learned[askey]
	if type(hosts) ~= "table" then
		return 1
	end
	local counts = {}
	for _, n in pairs(hosts) do
		n = tonumber(n)
		if n and n >= 1 and n <= 64 then
			n = math.floor(n)
			counts[n] = (counts[n] or 0) + 1
		end
	end
	local best, bestc = nil, 0
	for n, c in pairs(counts) do
		if c > bestc or (c == bestc and (best == nil or n < best)) then
			best, bestc = n, c
		end
	end
	if not best or bestc < 1 then
		return 1
	end
	return best
end

local function z2_prime(desync)
	local askey, hostkey = z2_ids(desync)
	if not z2_valid(askey, hostkey) then
		return
	end
	if z2_learned[askey] and z2_learned[askey][hostkey] then
		return
	end
	local hrec = z2_hrec(askey, hostkey)
	if hrec and hrec.nstrategy then
		return
	end
	local best = z2_best(askey)
	if best <= 1 then
		return
	end
	autostate = autostate or {}
	autostate[askey] = autostate[askey] or {}
	autostate[askey][hostkey] = { nstrategy = best }
end

local function z2_remember(askey, host, n)
	n = tonumber(n)
	if not z2_valid(askey, host) or not n or n < 1 or n > 64 then
		return
	end
	n = math.floor(n)
	z2_learned[askey] = z2_learned[askey] or {}
	if z2_learned[askey][host] == n then
		return
	end
	if not z2_learned[askey][host] then
		if z2_count >= Z2_MAX then
			z2_log("not saved " .. askey .. " " .. host .. ": list is full (" .. tostring(Z2_MAX) .. ")")
			return
		end
		z2_count = z2_count + 1
	end
	z2_learned[askey][host] = n
	if z2_flush() then
		z2_log("saved " .. askey .. " " .. host .. " -> " .. tostring(n))
	end
end

local function z2_trace(desync, askey, hostkey)
	-- desync.arg is replaced by the strategy circular just ran, so the
	-- caller passes the key captured before that call.
	local crec = z2_crec(desync)
	if crec and crec.z2_traced then
		return
	end
	if crec then
		crec.z2_traced = true
	end
	local prefix = tostring(askey)
	if not z2_valid(askey, hostkey) then
		-- Local addresses are already passed before the orchestrator.
		-- Stay quiet so a stray 192.168.x.x does not fill the log.
		if type(hostkey) == "string" and z2_is_ip(hostkey) and z2_private_ip(hostkey) then
			return
		end
		local why
		if type(hostkey) ~= "string" or hostkey == "" then
			why = "no hostname"
		else
			why = "hostname rejected: " .. hostkey
		end
		z2_log_once(prefix .. "|" .. why, prefix .. " " .. why, 60)
		return
	end
	local hrec = z2_hrec(askey, hostkey)
	local n = hrec and hrec.nstrategy
	local saved = z2_learned[askey] and z2_learned[askey][hostkey]
	local known = saved and saved == n
	local tag = known and "known" or "learning"
	local msg = askey .. " " .. hostkey .. " strategy " .. tostring(n) .. " (" .. tag .. ")"
	-- One line per host and strategy for this process. pass/saved/fail still
	-- log on the connections that actually change the counter. A restart prints
	-- the line again. A new strategy number prints it again too.
	z2_trace_said[askey] = z2_trace_said[askey] or {}
	if z2_trace_said[askey][hostkey] == n then
		return
	end
	z2_trace_said[askey][hostkey] = n
	if known then
		z2_known_said[askey] = z2_known_said[askey] or {}
		z2_known_said[askey][hostkey] = true
	end
	z2_log(msg)
end

local z2_learn_forget

local function z2_note_discord(hostkey, failed)
	if not Z2_DISCORD_NOTE or type(hostkey) ~= "string" or not hostkey:lower():find("discord", 1, true) then
		return
	end
	if not failed then
		z2_discord_bad = 0
		return
	end
	z2_discord_bad = z2_discord_bad + 1
	z2_log("discord fail " .. tostring(z2_discord_bad) .. "/" .. tostring(Z2_DISCORD_FAILS) .. " " .. hostkey)
	if z2_discord_bad >= Z2_DISCORD_FAILS then
		z2_log("discord failed " .. tostring(Z2_DISCORD_FAILS) .. " times in a row. Reconnect Discord so the new strategy is used")
		z2_discord_bad = 0
	end
end

local function z2_unlock(askey, hostkey, hrec)
	local prev = hrec.nstrategy
	if hrec.ctstrategy and hrec.ctstrategy > 1 then
		hrec.nstrategy = (hrec.nstrategy % hrec.ctstrategy) + 1
	end
	hrec.failure_counter = nil
	hrec.z2_ok = 0
	hrec.z2_bad = 0
	z2_learn_forget(askey, hostkey)
	if z2_known_said[askey] then
		z2_known_said[askey][hostkey] = nil
	end
	z2_log(askey .. " " .. hostkey .. " unlocked strategy " .. tostring(prev) .. ", re-learning from " .. tostring(hrec.nstrategy))
end

local function z2_commit(desync, askey, hostkey, before_n)
	if not z2_valid(askey, hostkey) then
		return
	end
	local hrec = z2_hrec(askey, hostkey)
	if not hrec or not hrec.nstrategy then
		return
	end
	local saved = z2_learned[askey] and z2_learned[askey][hostkey]
	-- circular() already moved on after its own failure threshold.
	-- Drop the saved strategy so the next restart does not pin it again.
	if before_n and hrec.nstrategy ~= before_n then
		hrec.z2_ok = 0
		hrec.z2_bad = 0
		if saved == before_n then
			z2_learn_forget(askey, hostkey)
			if z2_known_said[askey] then
				z2_known_said[askey][hostkey] = nil
			end
		end
		z2_log(askey .. " " .. hostkey .. " strategy " .. tostring(before_n) .. " -> " .. tostring(hrec.nstrategy) .. " (rotated)")
		return
	end
	local crec = z2_crec(desync)
	if not crec or crec.z2_judged then
		return
	end
	local failed = crec.failure and true or false
	-- Strict mode waits until the success detector has seen enough data.
	if Z2_STRICT and not failed and not (crec.nocheck and not crec.failure) then
		return
	end
	crec.z2_judged = true
	z2_note_discord(hostkey, failed)
	if saved == hrec.nstrategy then
		if failed then
			hrec.z2_bad = (hrec.z2_bad or 0) + 1
			z2_log(askey .. " " .. hostkey .. " strategy " .. tostring(hrec.nstrategy) .. " fail " .. tostring(hrec.z2_bad) .. "/" .. tostring(Z2_UNLOCK_FAILS))
			if hrec.z2_bad >= Z2_UNLOCK_FAILS then
				z2_unlock(askey, hostkey, hrec)
			end
		else
			hrec.z2_bad = 0
		end
		return
	end
	if failed then
		hrec.z2_ok = 0
		z2_log(askey .. " " .. hostkey .. " strategy " .. tostring(hrec.nstrategy) .. " not counted: this connection failed")
		return
	end
	hrec.z2_ok = (hrec.z2_ok or 0) + 1
	z2_log(askey .. " " .. hostkey .. " strategy " .. tostring(hrec.nstrategy) .. " pass " .. tostring(hrec.z2_ok) .. "/" .. tostring(Z2_LOCK_OK))
	if hrec.z2_ok >= Z2_LOCK_OK then
		z2_remember(askey, hostkey, hrec.nstrategy)
	end
end

function z2_learn_forget(askey, host)
	if not z2_learned[askey] or not z2_learned[askey][host] then
		return
	end
	z2_learned[askey][host] = nil
	z2_count = z2_count - 1
	z2_flush()
end

function z2_learn_selftest()
	z2_remember("tls", "learn-test.example", 4)
	local f = io.open(Z2_PATH, "r")
	local text = f and f:read("*a") or ""
	if f then
		f:close()
	end
	local ok = text:find("tls learn-test.example 4", 1, true) ~= nil
	z2_learn_forget("tls", "learn-test.example")
	z2_log(ok and "selftest ok" or "selftest FAIL")
end

z2_load()

if type(circular) == "function" then
	local z2_circular = circular
	circular = function(ctx, desync)
		local askey, hostkey = z2_ids(desync)
		pcall(z2_seed, desync)
		pcall(z2_prime, desync)
		local before_n = nil
		if z2_valid(askey, hostkey) then
			local hrec = z2_hrec(askey, hostkey)
			before_n = hrec and hrec.nstrategy or nil
		end
		local verdict = z2_circular(ctx, desync)
		pcall(z2_trace, desync, askey, hostkey)
		pcall(z2_commit, desync, askey, hostkey, before_n)
		-- Empty client ACKs keep matching a wide out-range forever when the
		-- client barely sends. Once this connection is decided, leave Lua.
		local crec = z2_crec(desync)
		if crec and crec.nocheck and ctx and type(lua_cutoff) == "function" then
			pcall(lua_cutoff, ctx, true)
		end
		return verdict
	end
	z2_log("started, " .. tostring(z2_count) .. " saved strategies, lock " .. tostring(Z2_LOCK_OK) .. ", unlock " .. tostring(Z2_UNLOCK_FAILS) .. (Z2_STRICT and ", strict" or "") .. ", outbound detectors")
else
	z2_log("circular() is missing, learning is off")
end
