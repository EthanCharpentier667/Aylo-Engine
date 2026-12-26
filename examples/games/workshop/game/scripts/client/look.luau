-- The painted look of the whole picture: the Atelier's screen effects.
engine.screenEffects({
	engine.effects.bloom({ threshold = 1.0, intensity = 0.25, radius = 32 }),
	engine.effects.sharpen({ amount = 0.75, mode = 1 }),
	engine.effects.kuwahara({ radius = 3.5, anisotropic = true, uniformity = 2, sharpness = 6, eccentricity = 1 }),
	engine.effects.sharpen({ amount = 0.8, mode = 1 }),
	engine.effects.chromaticAberration({ strength = 0.0025 }),
	engine.effects.vignette({ intensity = 0.35, radius = 0.8, softness = 0.5 }),
	engine.effects.tonemap({ mode = 2, exposure = 0.7 }),
})
