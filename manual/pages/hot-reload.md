# Hot reload

With `hotReload` on (the default in a debug build, see [Project settings](project-settings.md)), you edit the game
while it runs. The client and the server each watch the game folder and reload themselves, and each reload logs one line
on the error output: what reloaded, which files, how long it took, and what changed.

```
[HotReload] scripts: applied in 3.2 ms (modified scripts/ship.luau): system ship.move, component Ship
```

## What is followed

| Files | What happens |
|---|---|
| `scripts/**/*.luau` | The systems the file declares replace the running ones **in place**: entities and state are kept |
| `project.luau` | If it still runs, the game is **rebuilt** from the new settings; the world is lost |
| `assets/shaders/*` | A shader you loaded is compiled again; a typo keeps the last version on screen |
| `assets/**/*.capsule`, `.scene`, `.actor` | With `aylo.Capsule`, the file is read again with the files that use it, and what was spawned from them is respawned **in place**; a mistake keeps the last version (see [Reading and writing capsule files](capsule-files.md#when-you-save-a-file)) |
| `assets/**/*.particles` | With `aylo.Particle`, an [effect file](particles.md#effect-files) your game loaded is read again, and the emitters playing it start again with it; a mistake keeps the last version |
| `assets/**/*.animgraph` | With `aylo.Animation`, an [animation graph](animation.md#drive-it-with-a-state-machine) your game loaded is read again; each animator stays in its state if the new graph still has it, else it enters the first one; a mistake keeps the last version |

## Scripts

Saving a script runs it again. Its `engine.system` calls replace the systems of the same name, and a system you removed
from the file is removed from the game. If the file has an error, nothing changes and the error is logged.

When you save a file that other files [require](modules.md), those files run again too, directly or not, always after
the modules they use. The next `require` gives the new value, so the files that use a module see your change at once, and
you do not need to save them. Files that do not depend on it are left alone. Several files saved together reload as one.

If anything fails during that (a mistake in a file, a `require` of a file you deleted, a require cycle you just made),
nothing changes: the old code keeps running and the error is logged. Fix it and save again.

A module that no file requires any more is unloaded, and its systems are removed. A file that no module requires
(a new one, or one you have not wired in yet) is ignored when you save it: it runs from the moment a saved file requires
it, and the file that does is run again to find it. A new file of `scripts/behaviours/` is the exception: it runs as
soon as you save it, as when the game starts (see [The Behaviours folder](modules.md#the-behaviours-folder)).

Some changes cannot be applied in place, so the game is rebuilt (and the log says why):

- a component whose fields changed, a new replicated component, or a component you removed;
- an [event](systems.md#your-own-events) whose fields changed, or one you removed;
- a system that changed phase, or that has the name of a system of another script;
- a deleted script file.

Every file has its own variables, so a file that runs again starts from a clean set of globals; the state a system kept
in a `local` of its file starts again too.

Top-level code of a script runs again on every save: setup forms are safe (assets are known by path, and an input
action declared again with the same kind is kept as it is), but a call that spawns or changes the world at the top level
will run again. Put such code in a system.

Input actions are fixed once the game runs. A save that **adds** an action, or **changes the kind** of one, fails and
keeps the old code, with `Cannot add the input action 'jump': the layout is frozen, declare actions at startup (restart
the game to add one)` or `The input action 'move' is already declared with another kind: the layout is frozen, restart
the game to change it`. Restart the game to apply it.

## When the game cannot be built

If a rebuild fails (a typo in `project.luau`, for instance), the game stops with the error and waits: fix the file and
save, and it builds again.
