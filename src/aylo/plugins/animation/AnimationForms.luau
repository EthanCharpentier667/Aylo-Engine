engine.assets.animations = engine.forms.file("engine.assets.animations", "aylo.animation.load", {})
engine.assets.animgraph = engine.forms.file("engine.assets.animgraph", "aylo.animation.loadGraph", {})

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
	-- The script drives the animator now: its graph waits until engine.animation.resume.
	animator.direct = true
	-- What the clip playing goes on with if it is faded out, before the options change them for the new one.
	local fromLoop, fromSpeed = animator.loop ~= false, animator.speed or 1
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
		animator.fromState = animator.state -- a blend state is faded out as a blend
		animator.fromTime = animator.time or 0
		animator.fromSpeed = fromSpeed
		animator.fromLoop = fromLoop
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
	animator = animatorOf("engine.animation.stop", animator)
	animator.playing = false
	animator.direct = true
end

-- Plays the animator again, and gives it back to its graph if it has one.
engine.forms.describe("engine.animation.resume", "(animator: any) -> ()")
engine.animation.resume = function(animator)
	animator = animatorOf("engine.animation.resume", animator)
	animator.playing = true
	animator.direct = false
end

-- engine.animation.set / trigger / get: the parameters of an animator's graph, kept in the animator itself (the lists
-- parameterNames and parameterValues), so they replicate with it. A bool is stored as 1 or 0.
--
--   engine.animation.set(animator, "speed", velocity.x)
--   engine.animation.set(animator, "grounded", true)
--   engine.animation.trigger(animator, "attack")

-- Fails unless `name` names a parameter.
local function parameterOf(form, name)
	if type(name) ~= "string" or name == "" then
		engine.forms.fail(form, "expected the parameter's name second")
	end
	return engine.assetId(name)
end

-- Sets the value of `id` in two lists of `animator`, one place each: the field `namesField` and the field
-- `valuesField`.
local function setNamed(animator, namesField, valuesField, id, value)
	local names = animator[namesField] or {}
	local values = animator[valuesField] or {}
	-- Lists of different lengths (a table written by hand) are cut to the shorter one, as the engine reads them.
	local count = math.min(#names, #values)
	for index = 1, count do
		if names[index] == id then
			values[index] = value
			animator[valuesField] = values
			return
		end
	end
	local keptNames, keptValues = {}, {}
	for index = 1, count do
		keptNames[index] = names[index]
		keptValues[index] = values[index]
	end
	table.insert(keptNames, id)
	table.insert(keptValues, value)
	animator[namesField] = keptNames
	animator[valuesField] = keptValues
end

-- The value of `id` in the lists setNamed writes, or nil.
local function getNamed(animator, namesField, valuesField, id)
	local values = animator[valuesField] or {}
	for index, name in animator[namesField] or {} do
		if name == id then
			return values[index]
		end
	end
	return nil
end

local function setParameter(animator, id, value)
	setNamed(animator, "parameterNames", "parameterValues", id, value)
end

engine.forms.describe("engine.animation.set", "(animator: any, name: string, value: number | boolean) -> ()")
engine.animation.set = function(animator, name, value)
	local form = "engine.animation.set"
	animator = animatorOf(form, animator)
	local id = parameterOf(form, name)
	if type(value) == "boolean" then
		value = if value then 1 else 0
	elseif type(value) ~= "number" then
		engine.forms.fail(form, "expected the value third: a number or a boolean")
	end
	setParameter(animator, id, value)
end

engine.forms.describe("engine.animation.trigger", "(animator: any, name: string) -> ()")
engine.animation.trigger = function(animator, name)
	local form = "engine.animation.trigger"
	animator = animatorOf(form, animator)
	setParameter(animator, parameterOf(form, name), 1)
end

-- The value a script gave the parameter, or nil if it gave none (the graph's default then applies).
engine.forms.describe("engine.animation.get", "(animator: any, name: string) -> number?")
engine.animation.get = function(animator, name)
	local form = "engine.animation.get"
	animator = animatorOf(form, animator)
	return getNamed(animator, "parameterNames", "parameterValues", parameterOf(form, name))
end

-- engine.animation.setLayerWeight / layerWeight: the weight of a layer of an animator's graph, 0 to 1, kept in the
-- animator itself (the lists layerNames and layerWeights), so it replicates with it.
--
--   engine.animation.setLayerWeight(animator, "upper", 1)

-- Fails unless `name` names a layer.
local function layerOf(form, name)
	if type(name) ~= "string" or name == "" then
		engine.forms.fail(form, "expected the layer's name second")
	end
	return engine.assetId(name)
end

engine.forms.describe("engine.animation.setLayerWeight", "(animator: any, layer: string, weight: number) -> ()")
engine.animation.setLayerWeight = function(animator, layer, weight)
	local form = "engine.animation.setLayerWeight"
	animator = animatorOf(form, animator)
	local id = layerOf(form, layer)
	if type(weight) ~= "number" or weight < 0 or weight > 1 then
		engine.forms.fail(form, "expected the weight third: a number from 0 to 1")
	end
	setNamed(animator, "layerNames", "layerWeights", id, weight)
end

-- The weight a script gave the layer, or nil if it gave none (the graph's weight then applies).
engine.forms.describe("engine.animation.layerWeight", "(animator: any, layer: string) -> number?")
engine.animation.layerWeight = function(animator, layer)
	local form = "engine.animation.layerWeight"
	animator = animatorOf(form, animator)
	return getNamed(animator, "layerNames", "layerWeights", layerOf(form, layer))
end

-- engine.animation.setLayerSpeed / layerSpeed: what multiplies the speed of the states of a layer, the base one
-- included ("base"), kept in the animator itself (the lists layerSpeedNames and layerSpeeds), so it replicates with it.
-- The field `timeScale` slows down the whole animator, every layer at once.
--
--   engine.animation.setLayerSpeed(animator, "upper", 0.5)
engine.forms.describe("engine.animation.setLayerSpeed", "(animator: any, layer: string, speed: number) -> ()")
engine.animation.setLayerSpeed = function(animator, layer, speed)
	local form = "engine.animation.setLayerSpeed"
	animator = animatorOf(form, animator)
	local id = layerOf(form, layer)
	-- Not a number (0 / 0) is the one that differs from itself.
	if type(speed) ~= "number" or speed ~= speed or math.abs(speed) == math.huge then
		engine.forms.fail(form, "expected the speed third: a number")
	end
	setNamed(animator, "layerSpeedNames", "layerSpeeds", id, speed)
end

-- What multiplies the layer's speed: what a script gave it, or 1.
engine.forms.describe("engine.animation.layerSpeed", "(animator: any, layer: string) -> number")
engine.animation.layerSpeed = function(animator, layer)
	local form = "engine.animation.layerSpeed"
	animator = animatorOf(form, animator)
	return getNamed(animator, "layerSpeedNames", "layerSpeeds", layerOf(form, layer)) or 1
end

-- engine.animation.replaceAnimations(animator, from, to): every state and motion of the animator's graph, in every
-- layer, that plays a clip of the file `from` plays the clip of that name of the file `to`; nil plays those of `from`
-- again. Kept in the animator itself (the lists replacedAnimations and replacementAnimations), so it replicates.
--
--   engine.animation.replaceAnimations(animator, rifle, pistol)
--   engine.animation.replaceAnimations(animator, rifle, nil)
engine.forms.describe("engine.animation.replaceAnimations", "(animator: any, from: AssetId, to: AssetId?) -> ()")
engine.animation.replaceAnimations = function(animator, from, to)
	local form = "engine.animation.replaceAnimations"
	animator = animatorOf(form, animator)
	if typeof(from) ~= "AssetId" then
		engine.forms.fail(form, "expected the file to replace second: its id, from engine.assets.animations")
	end
	if to ~= nil and typeof(to) ~= "AssetId" then
		engine.forms.fail(
			form,
			"expected the file that replaces it third: its id, from engine.assets.animations, or nil for none"
		)
	end
	local replacements = animator.replacementAnimations or {}
	local keptFrom, keptTo = {}, {}
	for index, replaced in animator.replacedAnimations or {} do
		if replaced ~= from and replacements[index] ~= nil then
			table.insert(keptFrom, replaced)
			table.insert(keptTo, replacements[index])
		end
	end
	if to ~= nil and to ~= from then
		table.insert(keptFrom, from)
		table.insert(keptTo, to)
	end
	animator.replacedAnimations = keptFrom
	animator.replacementAnimations = keptTo
end

-- engine.animation.bone(ctx, entity, name) -> the entity of the exposed bone `name` of `entity`'s aylo.Animator, or nil
-- while it has none: list the bone in the animator's exposedBones, and its entity is there from the next frame.
--
--   local hand = engine.animation.bone(ctx, hero, "hand_r")
--   if hand then ctx.commands:setParent(sword, hand) end
engine.forms.describe("engine.animation.bone", "(ctx: CtxLike, entity: Entity, name: string) -> Entity?")
engine.animation.bone = function(...)
	local form = "engine.animation.bone"
	local forms = engine.forms
	forms.arguments(form, 3, ...)
	local ctx, entity, name = ...
	ctx = forms.context(form, ctx)
	if typeof(entity) ~= "Entity" then
		forms.fail(form, "expected the animated entity second")
	end
	if type(name) ~= "string" or name == "" then
		forms.fail(form, "expected the bone's name third")
	end
	local result = forms.callIn(form, ctx, "aylo.animation.bone", { entity = entity, name = name })
	if result.found then
		return result.bone
	end
	return nil
end
