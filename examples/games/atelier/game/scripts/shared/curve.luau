-- A value that goes through keys, { time, value } each, along a smooth curve (Hermite: each key's slope from its
-- neighbours, flat where it turns or holds).
local curve = {}

local function slopeAt(keys, i: number): number
	if i == 1 or i == #keys then
		return 0
	end
	local a, b, c = keys[i - 1], keys[i], keys[i + 1]
	if (b[2] - a[2]) * (c[2] - b[2]) <= 0 then
		return 0
	end
	return (c[2] - a[2]) / (c[1] - a[1])
end

function curve.at(keys, time: number): number
	if time <= keys[1][1] then
		return keys[1][2]
	end
	for i = 1, #keys - 1 do
		local a, b = keys[i], keys[i + 1]
		if time < b[1] then
			local h = b[1] - a[1]
			local s = (time - a[1]) / h
			local m0, m1 = slopeAt(keys, i) * h, slopeAt(keys, i + 1) * h
			local s2, s3 = s * s, s * s * s
			return (2 * s3 - 3 * s2 + 1) * a[2] + (s3 - 2 * s2 + s) * m0 + (-2 * s3 + 3 * s2) * b[2] + (s3 - s2) * m1
		end
	end
	return keys[#keys][2]
end

return curve
