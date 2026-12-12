# 16 · Hooks and Observers

## What it is

**Hooks** are functions the storage calls when a component's bytes are created, moved, copied or
destroyed. **Observers** are callbacks that run immediately when something happens to a component
(added, removed, set) or when an event fires.

Our ECS has hooks from v1, but **only for memory**. Observers are left for later.

## Why we need it

- **Hooks:** the [pool](04-pool.md) stores raw bytes. For a C++ component with a `std::vector` member,
  copying bytes with `memcpy` would be wrong; the storage must call the C++ constructor, move
  constructor and destructor. Hooks are how a type-erased storage does that.
- **Observers:** convenient for reactions ("when `Sprite` is added, load its texture"), but they run
  logic outside the schedule.

## How others do it

| ECS | Lifecycle hooks | Observers |
|---|---|---|
| flecs | `ctor`, `dtor`, `move`, `copy`, plus `on_add` / `on_remove` / `on_set` hooks | Observers on any event, with queries |
| Bevy | Component hooks (`on_add`, `on_insert`, `on_replace`, `on_remove`) | Observers and triggers |
| EnTT | Constructors run by typed storage | Signals: `on_construct`, `on_update`, `on_destroy` |
| Unity DOTS | Structs only (no lifecycle) | None built in |

## Our choice

| Mechanism | v1 | Purpose |
|---|---|---|
| **Memory hooks** (`construct`, `destruct`, `move`, `copy`) | Yes | Manage the component's own memory, nothing else |
| Gameplay reactions | Through `Added<T>` filters and [events](11-events.md) | Keep all logic in scheduled systems |
| Observers | v3, if a real need appears | Immediate reactions that cannot wait for a phase |

## How it works

### Memory hooks

```c++
struct TypeHooks {
    void (*construct)(void* dst, const void* context){nullptr};
    void (*destruct)(void* dst, const void* context){nullptr};
    void (*move)(void* dst, void* src, const void* context){nullptr};
    void (*copy)(void* dst, const void* src, const void* context){nullptr};
    const void* context{nullptr};  // owned by TypeInfo::hookContext
};
```

Every hook gets `context`. A C++ type ignores it (it is null). A type described at run time cannot be a template
argument, so its hooks find what they need there: a Luau component with list fields (`{ "vec2" }`) has the hooks of
`scripting::component::giveListHooks()`, whose context holds the declared defaults and the offset and lifecycle of each
of its `std::vector`s. `TypeInfo::hookContext` (a `shared_ptr`) owns the context; whoever keeps hooks past the call
that read them (a `ByteColumn`, a `CallBuffer`, a value a script builds) keeps a copy of it, so the context outlives
every value made with it. Registering the same layout again takes the new context, as it takes new defaults.

`detail::makeHooks<T>()` (in the type core, used by `AYLO_ECS_COMPONENT` and later by resources)
generates them from the C++ type, and leaves them **null** when the operation is trivial, or when the type
does not support it (no default constructor: no `construct`; move-only: no `copy`). A null hook means "use `memset` / `memcpy` / nothing", which is the fast path and
the case for every Luau component without a list field. A type without a `construct` hook may give **default bytes** instead
(`TypeInfo::defaults`, the size of a value, outside the layout hash): a Luau component puts its declared `defaults`
there, so a value made anywhere (a capsule, the editor's Add component, C++) starts from them, not from zeros.
Registering the same layout again takes its new defaults; a column keeps those it was made with.

| Storage action | Hook called | When null |
|---|---|---|
| `emplace` | `construct` | the type's default bytes (`TypeInfo::defaults`), or zero-fill without them |
| swap-and-pop `remove` | `move` (last → hole), then `destruct` (last) | `memcpy`, nothing |
| Column growth | `move` for each element | `memcpy` of the whole block |
| [Capsule](18-capsules.md) spawn | `copy` | `memcpy` |

### Reactions without observers

"When a player joins, give it a ship" and "when `SpriteRenderer` is added, check that its texture is
known" are written as systems:

```c++
void checkNewSprites(aylo::ecs::Query<const SpriteRenderer, aylo::ecs::Added<SpriteRenderer>> sprites,
                     aylo::ecs::Res<aylo::plugins::graphics::TextureAssets> textures) {
    for (auto [entity, sprite] : sprites) {
        if (textures->get(sprite.texture) == nullptr) {
            std::cerr << "A SpriteRenderer uses a texture nobody loaded\n";
        }
    }
}
```

"When an enemy dies, drop loot" is the same with `Removed<Enemy>`, which visits the entities that lost the
component or were despawned since the system last ran (see [Change detection](08-change-detection.md#removals)).

The reaction happens at a known point of the frame, in a known order with other systems, and is visible
in the schedule. An observer would run in the middle of whatever triggered it.

### When observers would be worth it

- Keeping an **index** in sync (a spatial grid that must update the moment a `Collider` is removed).
- **Editor tooling** that reacts to every change.

If those needs appear, observers can be added on top of the same events, without touching hooks.

## Connections

- Uses: [Component registry](02-component-registry.md) (hooks live in `ComponentInfo`).
- Used by: [Pool](04-pool.md), [Archetype tables](05-archetype-tables.md),
  [Capsules](18-capsules.md).

## Pitfalls

- **Gameplay in hooks.** A `construct` hook that plays a sound would run during a flush, in storage
  code, with no access to the world. Hooks only touch the component's own bytes.
- **Throwing from a hook.** A hook runs in the middle of a storage operation; it must not throw (`move`
  and `destruct` are `noexcept`).
- **Non-trivial Luau components.** There are none: Luau components are plain data by design.

## Open questions

- Is there a game feature that truly needs immediate observers (a spatial index for collisions)?
  (Team, after `CollisionPlugin` design)
