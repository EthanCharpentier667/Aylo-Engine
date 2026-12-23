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

-- engine.animation.play / crossfade / stop / resume: write an aylo.Animator, read from a query that writes it (or the
-- table given to spawn). Plain fields, so the server's choice replicates like any other.
--
--   engine.animation.play(animator, "Idle")
--   engine.animation.crossfade(animator, "Run", 0.2, { speed = 1.2 })
--   engine.animation.play(animator, "Attack", { loop = false, animations = attacks })
local playKeys = { "animations", "loop", "speed", "fade" }

-- Fails unless `animator` can be written as an aylo.Animator: a component view or a table.
local function animatorOf(form, animator)
	local kind = type(animator)
	if kind ~= "table" and kind ~= "userdata" then
		engine.forms.fail(form, "expected an aylo.Animator first, from a query that writes it")
	end
	return animator
end

-- Fails unless `clip` names a clip: its name, or its AssetId.
local function clipOf(form, clip)
	if type(clip) == "string" then
		if clip == "" then
			engine.forms.fail(form, "the clip's name cannot be empty")
		end
		return engine.assetId(clip)
	end
	if typeof(clip) ~= "AssetId" then
		engine.forms.fail(form, "expected the clip's name second")
	end
	return clip
end

-- Starts `clip` on `animator`, faded in over `fade` seconds from what it played; a clip already playing goes on.
local function start(form, animator, clip, fade, options)
	local forms = engine.forms
	local animations = options.animations
	if animations ~= nil and typeof(animations) ~= "AssetId" then
		forms.fail(form, "'animations' must be the id of a file, from engine.assets.animations")
	end
	forms.boolean(form, options, "loop")
	forms.number(form, options, "speed")
	animations = animations or animator.animations
	if options.loop ~= nil then
		animator.loop = options.loop
	end
	if options.speed ~= nil then
		animator.speed = options.speed
	end
	if animator.clip == clip and animator.animations == animations then
		animator.playing = true
		return
	end
	-- A crossfade always starts from the clip playing: one under way is cut short.
	if fade > 0 and animator.clip ~= nil then
		animator.fromAnimations = animator.animations
		animator.fromClip = animator.clip
		animator.fromTime = animator.time or 0
		animator.fade = 0
		animator.fadeDuration = fade
	else
		animator.fadeDuration = 0
		animator.fade = 0
	end
	animator.animations = animations
	animator.clip = clip
	animator.time = 0
	animator.playing = true
end

engine.forms.describe(
	"engine.animation.play",
	"(animator: any, clip: string | AssetId, options: { animations: AssetId?, loop: boolean?, speed: number?, fade: number? }?) -> ()"
)
engine.animation.play = function(animator, clip, options)
	local form = "engine.animation.play"
	animator = animatorOf(form, animator)
	clip = clipOf(form, clip)
	options = engine.forms.options(form, options, playKeys)
	engine.forms.number(form, options, "fade")
	start(form, animator, clip, options.fade or 0, options)
end

engine.forms.describe(
	"engine.animation.crossfade",
	"(animator: any, clip: string | AssetId, duration: number, options: { animations: AssetId?, loop: boolean?, speed: number? }?) -> ()"
)
engine.animation.crossfade = function(animator, clip, duration, options)
	local form = "engine.animation.crossfade"
	animator = animatorOf(form, animator)
	clip = clipOf(form, clip)
	if type(duration) ~= "number" or duration < 0 then
		engine.forms.fail(form, "expected the fade's duration third: seconds, 0 or more")
	end
	options = engine.forms.options(form, options, { "animations", "loop", "speed" })
	start(form, animator, clip, duration, options)
end

engine.forms.describe("engine.animation.stop", "(animator: any) -> ()")
engine.animation.stop = function(animator)
	animatorOf("engine.animation.stop", animator).playing = false
end

engine.forms.describe("engine.animation.resume", "(animator: any) -> ()")
engine.animation.resume = function(animator)
	animatorOf("engine.animation.resume", animator).playing = true
end
