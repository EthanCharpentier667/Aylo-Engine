-- The scene that is loaded, so that the server can put it back as its file says (server/main.luau).
local level = {}

local root = nil

function level.loaded(entity)
	root = entity
end

function level.root()
	return root
end

return level
