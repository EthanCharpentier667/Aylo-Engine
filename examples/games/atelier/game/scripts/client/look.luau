-- The painted look of the whole picture, the study's compositing in Blender redone with the engine's screen effects:
-- glare, a diamond sharpen, an anisotropic Kuwahara (the strokes), sharpened again and a little chromatic aberration.
-- No film grain: it reads as noise, not paint.
engine.screenEffects({
	engine.effects.bloom({ threshold = 1.0, intensity = 0.25, radius = 32 }),
	engine.effects.sharpen({ amount = 0.75, mode = 1 }),
	-- The Kuwahara is the costliest pass (it reads about pi x radius^2 x 2 pixels for each): 3.5 rather than 5 halves it.
	engine.effects.kuwahara({ radius = 3.5, anisotropic = true, uniformity = 2, sharpness = 6, eccentricity = 1 }),
	engine.effects.sharpen({ amount = 0.8, mode = 1 }),
	engine.effects.chromaticAberration({ strength = 0.0025 }),
	engine.effects.vignette({ intensity = 0.35, radius = 0.8, softness = 0.5 }),
	engine.effects.tonemap({ mode = 2, exposure = 0.7 }),
})
