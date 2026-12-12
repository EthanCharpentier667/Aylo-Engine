# Behaviours

A Behaviour is a script you attach to entities, in the style of Unity: you declare its fields, write the hooks
(`onStart`, `onUpdate`, `onDestroy`...) as methods, and each entity that has it runs them with its own `self`. You
need no knowledge of queries to write one. `engine.behaviour` is always there: there is nothing to turn on in
`project.luau`.

A Behaviour is a way of writing a [component](components.md) and some [systems](systems.md), not a second engine:
[What a Behaviour generates](#what-a-behaviour-generates) shows the same thing written by hand. So everything you know
about components holds: a Behaviour is saved in capsules, edited in the editor, replicated if you ask, and reloaded in
place.

```luau
-- scripts/behaviours/spinner.luau: runs without a require
local Spinner = engine.behaviour("game.Spinner", {
	fields = { speed = "f32" },
	defaults = { speed = 3.14 }, -- radians per second: half a turn
	side = "client",
})

function Spinner:onUpdate(dt)
	local transform = self:getComponent("aylo.Transform2D")
	transform.rotation += self.speed * dt
end

return Spinner
```

Then give the component to an entity, like any other: in a [capsule](capsules.md) node
(`game.Spinner = { speed = 6 }`), or from a system:

```luau
ctx.commands:spawn({ ["game.Spinner"] = {}, ["aylo.Transform2D"] = {}, ["aylo.SpriteRenderer"] = { texture = star } })
```

Put the file in `scripts/behaviours/` and it runs by itself, on every side, before the `server` and `client` entries:
no `require` needed, and a new file there runs as soon as you save it (see
[The Behaviours folder](modules.md#the-behaviours-folder)). Anywhere else in `scripts/`, it runs when a file
`require`s it, like any [module](modules.md).

## The declaration

`engine.behaviour(name, options)` declares the component `name` and returns the Behaviour, a table you write the hooks
on. Return it from the file so other files can require it.

| Option | Meaning |
|---|---|
| `fields` | **Required.** The fields of each entity's `self`, a table of field name to [type](components.md#field-types), a [list](components.md#list-fields) included (`{ "vec2" }`). An empty table is allowed. |
| `defaults` | The starting value of some fields; a field not listed starts at zero. A capsule node that leaves a field out (`game.Spinner = {}`) gets its default too. |
| `replication` | `"none"` (default), `"everyChange"` or `"spawnOnly"`: whether the server sends the fields to the clients, see [Where components live](components.md#where-components-live). |
| `presence` | `"both"` (default), `"serverOnly"` or `"clientOnly"`: which side the component exists on. |
| `side` | `"server"` (default), `"client"` or `"both"`: where the hooks run. One side for the whole Behaviour. |
| `whilePaused` | `false` (default) or `true`: whether the hooks run while the game is paused, see below. |
| `after`, `before` | Lists of names: systems, or other Behaviours, that the hooks run after or before. See [Ordering the hooks](#ordering-the-hooks). |

Any other option is an error. The first four are those of [`engine.ecs.component`](components.md#the-declaration).

### While the game is paused

A Behaviour is gameplay: none of its hooks runs while the game is paused, that is while the [editor](editor.md) edits
a scene, and after **Pause** until **Resume** or **Step**. An actor you open in the editor stays as you wrote it, and
its `onStart` runs when you press Play, as in Unity or Godot. A Behaviour that must run in the editor too (a preview
that follows what you edit) says `whilePaused = true`, as `@tool` does in Godot:

```luau
local Preview = engine.behaviour("game.Preview", { fields = {}, whilePaused = true })
```

In the [editor](editor.md#behaviours), the **Behaviours** panel lists them, with their file and the capsule nodes that
carry them.

### Ordering the hooks

Two Behaviours that write the same component in the same phase must say which runs first, as [two
systems](systems.md#two-systems-on-the-same-data) must. Without an order the game warns when it starts:

```
[Schedule] Systems of phase Update touch the same data with no order between them, found while they ran (not declared): 'game.BallLook.onUpdate' and 'game.PlayerLook.onUpdate' both use component 'aylo.Transform2D', one of them writing it. They run in the order they were added; order them with before / after
```

`after` and `before` give the order. Each name is applied to every hook, in the hook's phase:

```luau
local PlayerLook = engine.behaviour("game.PlayerLook", {
	fields = { size = "f32" },
	side = "client",
	after = { "game.BallLook" },          -- a Behaviour's name: all its hooks
	before = { "game.Marker.onUpdate" },  -- or one hook's system, or any system name
})
```

- **A Behaviour's name stands for its hooks** (it is the [group](systems.md#groups) of their systems): here
  `game.PlayerLook.onUpdate` runs after `game.BallLook.onUpdate`, its `onFixedUpdate` after
  `game.BallLook.onFixedUpdate`, and so on. Where the other Behaviour has no hook in that phase, its name orders
  nothing.
- **A system name** orders the hooks of its phase only: `before = { "game.Marker.onUpdate" }` orders the `onUpdate` of
  `game.PlayerLook`, and its `onStart` (in `PreUpdate`) ignores it.
- The other Behaviour can be declared in another file, before or after this one: the names are checked when the game
  starts, once every script has loaded. A name that is neither a system nor a Behaviour with a hook is an error then.
- A [hot reload](hot-reload.md) that changes `after` or `before` moves the hooks at once.
- Your own systems can run `after = { "game.PlayerLook" }` too.

## Hooks

Write a hook as a method of the Behaviour, `function Spinner:onUpdate(dt)`. Define only the ones you need.

| Hook | When it runs, for each entity that has the Behaviour |
|---|---|
| `onEnable(self)` | When the entity is switched on: once at the start, before `onStart`, then each time it is [switched on](systems.md#switching-an-entity-off) again (`PreUpdate` phase). |
| `onStart(self)` | Once, at the start of the first frame the entity has the Behaviour (the `PreUpdate` phase), before its first `onUpdate` or `onFixedUpdate`. |
| `onUpdate(self, dt)` | Every frame (`Update` phase), for what the players see: a dedicated server runs no `Update`. `dt` is the length of the frame, in seconds. |
| `onFixedUpdate(self, dt)` | Every fixed tick (`FixedUpdate` phase), where server gameplay goes. `dt` is the fixed step, in seconds. |
| `onDisable(self)` | When the entity is switched off: it, or one of its parents, got `aylo.Disabled` (`PreUpdate` phase). |
| `onDestroy(self)` | Once the entity lost the Behaviour: it was despawned, or the component was removed (`PostUpdate` phase, the frame it happened). |

An entity that gets the Behaviour during a frame starts at the beginning of the next one: its first `onUpdate` comes
after its `onStart`, never before. In one frame the lifecycle hooks run in this order: `onDisable`, `onEnable`, then
`onStart`.

While an entity is switched off, it runs no hook but `onDisable` (once, when it goes off): no `onUpdate`, no
`onFixedUpdate`, and it does not start. When it is switched on, `onEnable` runs, then the rest goes on.

```luau
local Lamp = engine.behaviour("game.Lamp", { fields = { lit = "bool" }, side = "client" })

function Lamp:onEnable()
	self.lit = true
end

function Lamp:onDisable()
	self.lit = false
end
```

`onDestroy` comes after the fact: **the fields are gone**, so reading `self.armed` in it is an error. `self.entity`,
`self.ctx` and the methods still work: on an entity that lost only the component, `getComponent` reads its other
components; on a despawned one, it gives `nil`, and `getParent` too. Spawn what must outlive it:

```luau
engine.ecs.component("game.Explosion", { fields = {} })
local Mine = engine.behaviour("game.Mine", { fields = { damage = "f32" } })

function Mine:onDestroy()
	self.ctx.commands:spawn({ ["game.Explosion"] = {} }) -- the mine is gone: start what comes after it
end
```

`onDisable` does not run when an entity is destroyed: only `onDestroy` does. A Behaviour given back to an entity that
lost it is a new one: it starts again.

Other functions you put on the Behaviour are helpers, called on `self` like the hooks:

```luau
function Turret:isHot()
	return self.heat > 10
end

function Turret:onUpdate(dt)
	if self:isHot() then
		self.heat -= dt
	end
end
```

A name that starts with `on` and a capital letter is taken for a hook, so a typo such as `onUpdat` is an error rather
than a hook that never runs: name your helpers without that prefix.

## `self`

| You write | What it does |
|---|---|
| `self.speed`, `self.speed = 2` | Reads or writes a field of the Behaviour, on this entity. |
| `self.entity` | The entity. You can keep it in a field of type `entity`, or as a table key with `self.entity.bits`. |
| `self:getComponent(name)` | A [view](components.md#reading-and-writing) of a component of the entity, or `nil` if it has none. |
| `self:hasComponent(name)` | Whether the entity has the component. |
| `self:getParent()` | A handle on the parent of the entity, or `nil`. See [The hierarchy](systems.md#the-hierarchy). |
| `self:getChildren()` | A list of handles on its children, a new list you can keep. |
| `self:getHandle(entity)` | A handle on any entity, for example one an event gave you. |
| `self:addComponent(name, fields)` | Gives the entity the component, its defaults with `fields` over them (`ctx.commands:add`). |
| `self:removeComponent(name)` | Takes the component away (`ctx.commands:remove`). |
| `self:destroy()` | Despawns the entity (`ctx.commands:despawn`). |
| `self.ctx` | The `ctx` of the generated system: [engine calls](engine-calls.md), resources, events, time. See [`ctx`](systems.md#ctx). A [form](setup-forms.md#forms-you-use-in-a-system) takes `self` itself: `engine.audio.play(self, sound)`. |

A **handle** is another entity seen the same way: it has `entity` and every method of the table above (`getComponent`,
`getParent`, `destroy`...), and no fields. Two handles on the same entity are equal (`child:getParent() == self`), and
writing a handle into a field of type `entity` writes its entity.

```luau
engine.ecs.component("game.Barrel", { fields = { cooldown = "f32" } })
local Turret = engine.behaviour("game.Turret", { fields = { heat = "f32" } })

function Turret:onFixedUpdate(dt)
	for _, barrel in self:getChildren() do
		local gun = barrel:getComponent("game.Barrel")
		if gun then
			gun.cooldown = math.max(gun.cooldown - dt, 0)
		end
	end
	if self.heat > 100 then
		self:addComponent("aylo.Disabled", {}) -- the turret and its barrels switch off
	end
end
```

Using a component through `self` needs no declaration: the generated system finds it the first time, as in
[What a system uses](systems.md#what-a-system-uses).

## What a Behaviour generates

`engine.behaviour("game.Spinner", ...)` with an `onUpdate` is exactly this:

```luau
engine.ecs.component("game.Spinner", { fields = { speed = "f32" }, defaults = { speed = 3.14 } })
engine.ecs.system("game.Spinner.onUpdate", {
	phase = "Update",
	side = "client",
	query = { write = { "game.Spinner" } },
	run = function(ctx)
		for entity, spinner in ctx.query do
			-- calls Spinner.onUpdate(self, ctx.delta), self being over (ctx, entity, spinner)
		end
	end,
})
```

- Each hook is a system named `<name>.<hook>`: `game.Spinner.onUpdate`, `game.Spinner.onFixedUpdate`,
  `game.Spinner.onStart`, in the [group](systems.md#groups) `game.Spinner`. Those names appear in errors and
  [script limits](project-settings.md#script-limits), and your systems can run `after` or `before` them, or the whole
  Behaviour by its name.
- `onStart` is the system `game.Spinner.onStart`, in `PreUpdate`. It visits the entities without the tag
  `game.Spinner.Started`, gives them the tag and calls the hook; the other hooks skip an entity until it has the tag.
- `onEnable` and `onDisable` come together, with the tag `game.Spinner.Active`: `game.Spinner.onEnable` visits the
  entities switched on without the tag and gives it, `game.Spinner.onDisable` visits those with the tag that
  `ctx:isEnabled` finds switched off and takes it away. Writing one of the two hooks makes both systems.
- `game.Spinner.onDestroy` is a query with `removed = { "game.Spinner" }` (see
  [Reacting to a removal](systems.md#reacting-to-a-removal)). It takes the tags away too, so it exists as soon as a
  Behaviour has a tag, even without an `onDestroy` hook.
- The tags live only on the side of the hooks and are never sent.
- On a client (`side = "client"` or `"both"`), a Behaviour with `replication` reads its component instead of writing
  it: the server owns those fields, so `self.speed = 2` is an error there.

Since a Behaviour is a component and systems, the rest of the engine sees nothing new: a system can query
`game.Spinner` like any component, and a [hot reload](hot-reload.md) of the file replaces the hooks in place. The
entities keep their fields, and the ones already started (or enabled) are not started (or enabled) again.

## Cost

A hook is one Luau call per entity and per frame (or tick). That is right for gameplay: players, enemies, doors,
pickups. For thousands of entities that all do the same thing, such as bullets or particles, write a
[system](systems.md), which visits them all in one call.

## Pitfalls

!!! warning "A view lives only during the hook"
    `self:getComponent` gives a view that is valid until the hook returns. Call it in each hook: keeping it in a field
    is an error (`cannot keep a view in self.transform`), and a view kept in a local of the file fails the next frame
    with `... is no longer valid`. Keep the entity instead (`self.target = other.entity`), and get its components again.

- **Changes are deferred.** `addComponent`, `removeComponent` and `destroy` happen at the end of the phase, as
  [commands](systems.md#commands) do: right after `self:destroy()`, the entity still has its components.
- **Only declared fields.** `self.cooldown = 3` on a field you did not declare is an error. The state of a Behaviour
  lives in its fields, so it is replicated, saved in capsules, reset when you stop the game and kept by hot reload; a
  plain Luau table would be none of those.
- **Two Behaviours on the same data.** Two client Behaviours that place sprites both write `aylo.Transform2D`: give one
  of them `after = { "<the other>" }`, see [Ordering the hooks](#ordering-the-hooks).
- **One side.** The hooks of a Behaviour all run on its `side`. What only a client shows (an animation, a sound) goes
  in a `side = "client"` Behaviour, and the gameplay in a server one.

## Errors

| Message | Cause |
|---|---|
| `engine.behaviour 'game.Spinner': 'fields' is required: ...` | The declaration has no `fields` table |
| `engine.behaviour 'game.Spinner': unexpected 'phase', expected 'fields', ...` | An option that does not exist |
| `engine.behaviour 'game.Spinner': the field 'getParent' has the name of a method of self: rename it` | A field named `entity`, `ctx`, like a hook or like a method of `self` |
| `engine.behaviour 'game.Spinner': 'onUpdat' is not a hook (hooks are onStart, onEnable, onDisable, onUpdate, onFixedUpdate, onDestroy); ...` | A function whose name starts with `on` and a capital letter, and is not a hook |
| `engine.behaviour 'game.Spinner': 'onUpdate' is defined twice` | The same hook written twice |
| `engine.behaviour 'game.PlayerLook': 'after' must be a list of names of systems or Behaviours, such as { "game.BallLook" }` | `after` or `before` that is not a list of strings |
| `engine.behaviour 'game.PlayerLook': 'after' names the Behaviour itself: its hooks cannot run after themselves` | The Behaviour named in its own `after` or `before` |
| `System 'game.PlayerLook.onUpdate' runs after 'game.BalLook', which is not a system of phase Update nor a group of systems: ...` | A name that is no system and no Behaviour with a hook (when the game starts) |
| `engine.behaviour 'game.Spinner': 'speed' is a field or a method of self, a function cannot take its name` | A helper named like a field or a method |
| `'game.Spinner' has no field 'cooldown': a Behaviour keeps its state in its declared fields, add it to 'fields'` | Writing a field that is not declared |
| `'game.Spinner' has no field 'cooldown'` | Reading a field that is not declared, and is no method or helper |
| `cannot keep a view in self.transform: a view only lives during the hook, call self:getComponent in each hook` | Writing a view into a field |
| `cannot use self.armed: in onDestroy, the entity no longer has 'game.Mine' and its fields are gone` | A field read or written in `onDestroy` |
| `getComponent is a method: call it with ':', as in self:getComponent(...)` | `self.getComponent(...)` written with a `.` (any method) |
| `getComponent expects the name of a component: ...` | A name that is not a string (also `hasComponent`, `addComponent`, `removeComponent`) |
| `getHandle expects an entity: ...` | `self:getHandle` with something that is not an entity |
| `cannot write 'speed': the view of 'game.Spinner' is read-only` | A client hook writing a replicated field |
| `an entity handle has no 'speed': ...`, `cannot write 'speed' on an entity handle: ...` | A field read or written on a handle: get its component instead |

An error inside a hook is reported with the name of its system (`game.Spinner.onUpdate`), and the game goes on, as for
any [system](systems.md#errors).

## See also

- [Components](components.md) and [Systems](systems.md): what a Behaviour is made of.
- [Capsules](capsules.md): put a Behaviour on the nodes of a capsule.
- [Editor](editor.md#behaviours): make a Behaviour and attach it to nodes from the editor.
- [Hot reload](hot-reload.md): editing a Behaviour while the game runs.
