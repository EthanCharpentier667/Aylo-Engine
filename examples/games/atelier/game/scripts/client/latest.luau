-- The latest state of a mannequin this client has seen. A state can arrive after a newer one: it would put the
-- mannequin back where it was a moment before (into the clip it had just left, for a frame or two). Its phase only goes
-- forward and the time in it only grows, so a state behind the latest one is old: the latest one stands for it.
local latest = {}

local seen = {}

local fields =
	{ "position", "yaw", "phase", "phaseTime", "walking", "action", "side", "actionTime", "actions", "blueOut", "redOut", "brush", "tip" }

-- The mannequin's state to show: `data` (its atelier.Painter), or the latest one seen if `data` is older.
function latest.of(entity, data)
	local last = seen[entity.bits]
	if last and (data.phase < last.phase or (data.phase == last.phase and data.phaseTime < last.phaseTime)) then
		return last
	end
	local copy = {}
	for _, name in fields do
		copy[name] = data[name]
	end
	seen[entity.bits] = copy
	return copy
end

-- Forget the mannequins that are gone: those whose bits are not in `alive`.
function latest.keep(alive: { [number]: boolean })
	for bits in seen do
		if not alive[bits] then
			seen[bits] = nil
		end
	end
end

return latest
