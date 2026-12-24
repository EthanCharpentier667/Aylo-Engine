engine.assets.animations = engine.forms.file("engine.assets.animations", "aylo.animation.load", {})

-- engine.animation.clips(ctx, animations) -> the names of the clips of a file (its id, from engine.assets.animations),
-- in the file's order. Fails with the reason when the file cannot be read.
engine.animation = engine.animation or {}

engine.forms.describe("engine.animation.clips", "(ctx: CtxLike, animations: AssetId) -> { string }")
engine.animation.clips = function(...)
	local form = "engine.animation.clips"
	local forms = engine.forms
	forms.arguments(form, 2, ...)
	local ctx, animations = ...
	ctx = forms.context(form, ctx)
	if typeof(animations) ~= "AssetId" then
		forms.fail(form, "expected the animations second: their id, from engine.assets.animations")
	end
	local result = forms.callIn(form, ctx, "aylo.animation.clips", { animations = animations })
	if result.error ~= "" then
		forms.fail(form, result.error)
	end
	return result.names
end
