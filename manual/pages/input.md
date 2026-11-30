# Input

Input gives your game the keyboard, the mouse and a gamepad through **actions**: you name what the player does
(`move`, `jump`, `shoot`), bind keys and buttons to it once, and read the action in your systems. The same action
works on every device the player uses, and in a networked game the engine sends it to the server for you.

Input comes with the `aylo.Input` plugin, on the client. Listing `aylo.graphics` brings it too, so most games have
nothing to add to `project.luau`.

## A first action

Declare actions at the top level of a script that both sides load, then read them in a client system:

```luau
engine.input.action("move", "vector2", {
	bind = {
		{ up = "W", down = "S", left = "A", right = "D" },
		{ x = "GamepadLeftX", y = "GamepadLeftY" },
	},
})
engine.input.action("jump", "button", { bind = { "Space", "GamepadSouth" } })

engine.ecs.system("game.Walk", {
	phase = "Update",
	side = "client",
	query = { write = { "aylo.Transform2D" }, with = { "game.Player" } },
	run = function(ctx)
		local move = engine.input.read(ctx, "move").value
		local jump = engine.input.read(ctx, "jump")
		for _, transform in ctx.query do
			transform.position.x += move.x * 200 * ctx.delta
			if jump.pressed then
				print("jump!")
			end
		end
	end,
})
```

`engine.input.read(ctx, action)` reads the action on this machine. In a networked game, the server reads what a player
sent with `engine.input.read(ctx, entity, action)` instead (see [Reading on the server](#reading-on-the-server)).

## Actions

`engine.input.action(name, type, { bind })` declares an action and its bindings. Declare each action once, at load
time (the top level of a file), not in a system.

| Type | Value | For |
|---|---|---|
| `"button"` (the default) | `0` or `1` | jump, shoot, open a menu |
| `"axis"` | one number, `-1` to `1` | steering, a throttle |
| `"vector2"` | `{ x, y }`, each `-1` to `1` | moving, aiming, looking |

### Bindings

An action has as many bindings as you want, from any device. Every frame each binding is read and **the one with the
largest value wins**, so the keyboard and the gamepad drive the same action without adding up.

| Binding | Meaning |
|---|---|
| `"Space"` | one control by name; for a `"vector2"` it drives `x` |
| `{ control = "MouseDeltaX", scale = 0.5 }` | one control, its value multiplied by `scale` |
| `{ negative = "A", positive = "D" }` | two buttons making an axis: `-1`, `0` or `1` |
| `{ up = "W", down = "S", left = "A", right = "D" }` | four buttons making a vector; diagonals are normalized to length 1 |
| `{ x = "GamepadLeftX", y = "GamepadLeftY" }` | two analog controls making a vector |

A binding table of any other shape is an error naming the form and the binding:
`engine.input.action: binding 2: expected a control name, {control, scale}, {negative, positive}, {up, down, left, right} or {x, y}`.

### Reading an action

`engine.input.read(ctx, action)` returns the action's state this frame:

| Field | Type | Meaning |
|---|---|---|
| `value` | vector `{ x, y }` | the action's value; a button or an axis uses `x` only |
| `held` | boolean | the action is down this frame |
| `pressed` | boolean | it went down this frame |
| `released` | boolean | it went up this frame |

An axis or a vector counts as held when its length is at least `0.5`, so `pressed` works on a stick too. A key pressed
and released between two frames still counts as held for one frame: a fast tap is never lost.

`ctx` is the `ctx` of a system or a [Behaviour's](behaviours.md) `self`. The form makes the engine call
`aylo.input.read` (`ctx.call("aylo.input.read", { action = "jump" })` does the same).

## Control names

Controls are named with text. Keys are **physical positions**, named after the US QWERTY layout: `"W"` is the key right
of Tab on every keyboard, `Z` on a French one, so WASD lands on ZQSD with no setting.

| Device | Names |
|---|---|
| Letters and digits | `"A"` to `"Z"`, `"Num0"` to `"Num9"` |
| Function keys | `"F1"` to `"F12"` |
| Arrows and navigation | `"Up"`, `"Down"`, `"Left"`, `"Right"`, `"PageUp"`, `"PageDown"`, `"Home"`, `"End"`, `"Insert"`, `"Delete"` |
| Editing | `"Space"`, `"Enter"`, `"Tab"`, `"Backspace"`, `"Escape"` |
| Modifiers | `"LeftShift"`, `"RightShift"`, `"LeftControl"`, `"RightControl"`, `"LeftAlt"`, `"RightAlt"`, `"LeftSuper"`, `"RightSuper"`, `"Menu"` |
| Punctuation | `"Apostrophe"`, `"Comma"`, `"Minus"`, `"Period"`, `"Slash"`, `"Semicolon"`, `"Equal"`, `"LeftBracket"`, `"Backslash"`, `"RightBracket"`, `"Grave"` |
| Locks and system | `"CapsLock"`, `"ScrollLock"`, `"NumLock"`, `"PrintScreen"`, `"Pause"` |
| Keypad | `"Keypad0"` to `"Keypad9"`, `"KeypadDecimal"`, `"KeypadDivide"`, `"KeypadMultiply"`, `"KeypadSubtract"`, `"KeypadAdd"`, `"KeypadEnter"`, `"KeypadEqual"` |
| Mouse buttons | `"MouseLeft"`, `"MouseRight"`, `"MouseMiddle"`, `"MouseX1"`, `"MouseX2"` |
| Mouse movement | `"MouseDeltaX"`, `"MouseDeltaY"`: pixels moved this frame; `"MouseScrollX"`, `"MouseScrollY"`: wheel steps this frame |
| Gamepad buttons | `"GamepadSouth"`, `"GamepadEast"`, `"GamepadWest"`, `"GamepadNorth"`, `"GamepadLeftBumper"`, `"GamepadRightBumper"`, `"GamepadBack"`, `"GamepadStart"`, `"GamepadGuide"`, `"GamepadLeftThumb"`, `"GamepadRightThumb"`, `"GamepadDpadUp"`, `"GamepadDpadRight"`, `"GamepadDpadDown"`, `"GamepadDpadLeft"` |
| Gamepad axes | `"GamepadLeftX"`, `"GamepadLeftY"`, `"GamepadRightX"`, `"GamepadRightY"`: `-1` to `1`; `"GamepadLeftTrigger"`, `"GamepadRightTrigger"`: `0` to `1` |

- **Up is positive** on every Y: `up` of a WASD vector, a stick pushed up and the mouse moved up all give `+y`.
- **Gamepad buttons are named by position**: `"GamepadSouth"` is A on an Xbox pad, Cross on a PlayStation pad, B on a
  Nintendo one.
- **Sticks have a dead zone** of `0.15`: smaller values read `0`, and the rest is stretched to keep the full range.

## Reading on the server

In a networked game, a client sends the state of its actions to the server every tick; you write no code for that.
The server reads what a player sent with the entity that player owns:

```luau
engine.ecs.system("game.MovePlayers", {
	phase = "FixedUpdate",
	side = "server",
	query = { write = { "aylo.Transform2D" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs" },
	run = function(ctx)
		for entity, transform in ctx.query do
			local move = engine.input.read(ctx, entity, "move")
			transform.position.x += move.vector.x * 4
		end
	end,
})
```

It returns `{ held, pressed, released, axis, vector, clientTime }`. Both sides must declare the same actions, so
declare them in a file both load. `aylo.Transform2D` is not replicated: to show the move on the clients, write a
replicated component of yours and copy it into the transform on the client, as the [quickstart](quickstart.md#step-4-move-the-ship)
does. See [Networking](networking.md#inputs).

## Capture the cursor (mouse-look)

A first-person or third-person camera turns with the mouse. For that the cursor must not leave the window: you
*capture* it. A captured cursor is hidden, stays in the window, and `"MouseDeltaX"` / `"MouseDeltaY"` keep reporting the
movement however far the mouse goes.

Capture it from the start in `project.luau`:

```luau
engine.settings.window.captureCursor = true
```

Or capture and release it while the game runs, for a pause menu:

| Call | Arguments | Result |
|---|---|---|
| `aylo.graphics.captureCursor` | `capture` (`true` by default: capture; `false`: give the cursor back) | nothing |

The change takes effect at the start of the next frame. The `aylo.CursorCapture` resource tells you where it stands
(client side; read it with `resources = { read = { "aylo.CursorCapture" } }`):

| Field | Type | Meaning |
|---|---|---|
| `wanted` | `bool` | What your game asked for: the setting, then the last `captureCursor` call |
| `focused` | `bool` | Whether the window has the focus |
| `captured` | `bool` | Whether the cursor is captured now |

The engine gives the cursor back on its own when the player switches to another window, and captures it again when
they come back, as long as `wanted` is `true`.

In the [editor](editor.md), the cursor is captured only in the **Game** panel: while the game plays (Play, not paused)
and the Game panel has the focus. Anywhere else (editing, paused, another panel focused) `captured` stays `false`, so
the editor keeps its cursor. While the game holds it, **Escape** always gives it back, whatever your game does with the
key; a click on the game captures it again.

The engine does not decide which key frees the cursor: many games use Escape for a menu. This recipe toggles the
capture with Escape and turns a camera with the mouse:

```luau
engine.input.action("look", "vector2", { bind = { { x = "MouseDeltaX", y = "MouseDeltaY" } } })
engine.input.action("menu", "button", { bind = { "Escape" } })

local yaw, pitch = 0, 0
local sensitivity = 0.003 -- radians per pixel

engine.ecs.system("game.MouseLook", {
	phase = "Update",
	side = "client",
	resources = { read = { "aylo.CursorCapture" } },
	calls = { "aylo.input.read", "aylo.graphics.captureCursor" },
	run = function(ctx)
		local cursor = ctx.resources["aylo.CursorCapture"]
		if ctx.call("aylo.input.read", { action = "menu" }).pressed then
			ctx.call("aylo.graphics.captureCursor", { capture = not cursor.wanted })
		end
		if not cursor.captured then
			return -- the menu is open, or the window lost the focus: the mouse is the player's
		end
		local look = ctx.call("aylo.input.read", { action = "look" }).value
		yaw -= look.x * sensitivity
		pitch = math.clamp(pitch + look.y * sensitivity, -1.5, 1.5)
		-- turn your camera's aylo.Transform3D with yaw and pitch here
	end,
})
```

`"MouseDeltaX"` is the movement of the frame in pixels, to the right; `"MouseDeltaY"` is up positive. A server has the
call too, and it does nothing there: there is no window.

## Pitfalls

- **Declare at load time.** `engine.input.action` belongs at the top level of a script. An action declared in a system
  is declared again every frame.
- **Unknown names** are errors that name them: `Unknown control 'Spcae'`, `Unknown input action: jmup`,
  `Unknown action type 'stick' (expected 'button', 'axis' or 'vector2')`.
- **The client reads, the server is told.** `engine.input.read(ctx, "jump")` on a server has no keyboard to read; use
  the entity form there.
- **Text typed by the player** (a name, a chat line) is not an action: use a text field of the
  [user interface](ui.md) (`aylo.UiTextInput`), which follows the keyboard layout.
- **One gamepad**: only the first connected gamepad is read. On macOS, a controller that Apple's GameController
  framework handles natively (a Switch Pro Controller) is detected but reads as idle.
- When the window loses the focus, every key and button is released, so nothing stays stuck after an Alt-Tab.

## See also

- [Setup forms](setup-forms.md#engineinput): the `engine.input.action` form among the others.
- [Engine calls](engine-calls.md#input): `aylo.input.addAction`, `bind`, `bindAxis`, `bindVector` and `read`.
- [Networking](networking.md#inputs): how inputs travel to the server.
- [Accessibility](accessibility.md): letting players rebind and use any device.
