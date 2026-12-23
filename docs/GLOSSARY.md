# Glossary

The words the code and documents use, and what each one means. Look a word up here when
its meaning in the code is not clear. Terms are grouped by the part of the engine they
belong to.

## The engine

| Term          | Meaning                                                                                                                                                                                                                                |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Actor         | Anything in the world that moves or acts: the player, an enemy, a projectile's owner. An actor is a set of components, not a class in a hierarchy. See [`actor.hpp`](../core/include/advanced_platformer/actor/actor.hpp).             |
| Component     | One part of an actor, such as its body, its movement, its health or its brain. Most are optional; what an actor has decides what it can do.                                                                                            |
| World         | Owns the actors, pickups, projectiles, level exit, rooms and world clock for one level. See [`world.hpp`](../core/include/advanced_platformer/world/world.hpp).                                                                        |
| System        | A function that updates one kind of component for every actor that has it, such as movement, attacks or senses. `updateWorldSimulation` runs them in a fixed order.                                                                    |
| Step, tick    | One fixed update of the simulation, 1/60 of a second. The two words mean the same thing.                                                                                                                                               |
| `deltaTime`   | The length of the step a system is running, in seconds.                                                                                                                                                                                |
| Intentions    | What an actor wants to do this step: move, jump, attack, aim, climb. The player's come from the keyboard and mouse, an NPC's from its brain. Movement and combat read only intentions. See `InputIntentions`.                          |
| Body          | An actor's box in the world and its velocity. See [`body.hpp`](../core/include/advanced_platformer/physics/body.hpp).                                                                                                                  |
| AABB          | An axis-aligned bounding box: a rectangle placed by its top-left corner, used for every body and for collision.                                                                                                                        |
| Feet          | The middle of a body's bottom edge, where it stands. Levels place actors by their feet.                                                                                                                                                |
| Tile, cell    | A tile is a square of the map with its own rules (blocks movement, blocks sight, climbable, breakable). A cell is a tile's position on the grid, written `{column, row}`.                                                              |
| Tile map      | The level's grid of tiles. See [`tile_map.hpp`](../core/include/advanced_platformer/world/tile_map.hpp).                                                                                                                               |
| Touch damage  | Hurt from a tile, such as spikes, that the body overlaps. It lifts the actor, waits `repeatSeconds` after any hurt before hurting again, and navigation keeps clear of it. See `TouchDamage`.                                          |
| Gun, ammo     | An item with a `weapon` is a gun. Using it from the bag makes its shot the primary attack, and each shot spends one of its ammo item. See `Actor::equippedWeapon`.                                                                     |
| World clock   | The world's running time in seconds, advanced once at the start of every step.                                                                                                                                                         |
| Timer         | A `float` on a component that counts down to zero or up to a length, such as `coyoteRemaining`.                                                                                                                                        |
| Stamp         | The world clock's time when something happened, such as `lastDamageTimeSeconds`. Readers ask how long ago it was.                                                                                                                      |
| World request | A change a system asks for during a step, such as removing an actor, applied once the systems that might be reading the lists have finished. See [`world_requests.hpp`](../core/include/advanced_platformer/world/world_requests.hpp). |

## Movement

| Term        | Meaning                                                                                                                                                                                                                        |
| ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Platformer  | An actor with platformer movement: it walks, jumps and falls under gravity. The player is one.                                                                                                                                 |
| Flyer       | An actor with flying movement: it moves in any direction and ignores gravity.                                                                                                                                                  |
| Climber     | A platformer that can also hold climbable walls and ceilings. See `SurfaceClimb`.                                                                                                                                              |
| Pounce      | A leap along the aim from whatever the actor rests on: floor, wall or ceiling. The spider damages by contact while it flies. See `Pounce`.                                                                                     |
| Attack slot | One of an actor's two attacks, primary or secondary. Each holds a bite, a ranged weapon, contact damage or a pounce; the slot's intention presses it and its facts describe it.                                                |
| Surface     | Where a body rests in a cell: its floor, its left or right wall, or its ceiling. Only a climber uses walls and ceilings.                                                                                                       |
| Grounded    | Standing on something solid this step.                                                                                                                                                                                         |
| Coyote time | A short window after walking off a ledge in which a jump still works.                                                                                                                                                          |
| Jump buffer | A short window in which a jump pressed just before landing still happens on landing.                                                                                                                                           |
| Ledge grab  | Catching a ledge's edge while falling past it and pressing toward it, then hanging there. Pressing toward the ledge (at once after a fresh press, or after a short hang if held) or jump climbs over it; down or away lets go. |
| Traversal   | A kind of move between two places: walk, fall, jump, climb or fly.                                                                                                                                                             |

## NPC behaviour

| Term                | Meaning                                                                                                                                      |
| ------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| NPC                 | An actor with a brain, which decides its intentions instead of a player.                                                                     |
| Senses              | How far an NPC notices and how long it remembers. Tuned in content.                                                                          |
| Perception          | What an NPC saw or heard in the latest sensing update. Replaced every update.                                                                |
| Brain               | What an NPC knows between updates: its target, its memory of where the target was, and the rooms it has entered.                             |
| Entered room        | A room an NPC's feet have been in this level, walls included. Only entered rooms show it the exit and pickups. See `RoomDiscovery`.          |
| Unexplored door     | A doorway from an entered room into one the NPC has not entered.                                                                             |
| Target              | The actor an NPC is after, usually the player. Not the same as a goal.                                                                       |
| Fact                | A yes-or-no answer about an NPC this update, such as `targetVisible` or `hasPatrol`, that its transitions test.                              |
| Script fact         | A fact a Lua script answers for its machine's transitions, such as the bot's `targetClosingIn`.                                              |
| State               | What an NPC is doing, such as patrol, chase or bite: a named state in its machine.                                                           |
| Activity            | What a state does each step, written in Lua.                                                                                                 |
| Patrol              | Two points an NPC walks or flies between while it has no target.                                                                             |
| World event         | Something a simulation step recorded: a landing, a shot or a knockback. Senses hear the audible ones; the presentation script sees them all. |
| Presentation script | `presentation.lua`: decides which effects answer a world event, and how strong. The engine applies them.                                     |

## Navigation

| Term              | Meaning                                                                                                                                      |
| ----------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| Goal              | The point a path heads for. It need not be somewhere the actor can be.                                                                       |
| Location          | A place the search works with: a cell and a surface.                                                                                         |
| Connection        | One move from a location to a nearby one, with its traversal, its cost and any recorded inputs.                                              |
| Search            | The A\* search in `route_search` that finds the cheapest route.                                                                              |
| Expand            | For the search, to look at every connection leaving a location.                                                                              |
| Heuristic         | A guess of the cost still to go. It must never guess more than the real cost.                                                                |
| Route             | What the search returns: a start location and the steps from it, in cells and surfaces.                                                      |
| Path              | What navigation gives an actor: a route turned into waypoints, in world coordinates.                                                         |
| Waypoint          | Where the body's feet rest at the end of one step of a path, with how the step is travelled.                                                 |
| Destination       | Where one step of a route or path leads.                                                                                                     |
| Find              | To produce a path for an actor, with `findActorPath`. Finding runs a search.                                                                 |
| Follow            | To turn a path into intentions, step by step, with the path follower.                                                                        |
| Traversal profile | Everything a platformer's connections depend on: body size, movement, climbing and the step. Actors with the same profile share connections. |
| Connection cache  | Where the connections for each cell and profile are kept between searches.                                                                   |
| Fill              | The background work that builds the cache a little at a time, each step.                                                                     |
| Deferred          | A search that stopped because the cache did not hold a cell it needed yet. The caller tries again later.                                     |

## Presentation and content

| Term                | Meaning                                                                                                                                                     |
| ------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Render scene        | The list of plain draw commands built from the world each frame, before anything touches OpenGL.                                                            |
| Internal resolution | The 320 by 180 image the game draws, scaled to fit the window.                                                                                              |
| Atlas               | The one image every sprite is cut from.                                                                                                                     |
| Cover               | Tiles that block sight but can be walked into, such as grass. Whatever stands in cover is hidden from anyone outside it.                                    |
| Catalog             | A JSON file of named definitions, such as `actors.json` or `items.json`.                                                                                    |
| Definition          | One named entry in a catalog, which levels refer to by name.                                                                                                |
| Legend              | The part of `pieces.json` that says what each character in a piece's map rows means.                                                                        |
| Room                | One grid slot of a generated level, with the doors the layout gave it. The generator fills it with a matching piece.                                        |
| Room piece          | A hand-drawn room with a role and doors on its edges, one file in `pieces/`. A room gets one whose doors match exactly.                                     |
| Room layout         | The grid slots a generated level's rooms fill, the doors between them, and which room is the exit.                                                          |
| Main route          | The rooms of a room layout from the start to the exit, grown first. The other rooms are side branches off it. Only a run without `roomsPerDeadEnd` has one. |
| Route               | One of the two or three ways from the start to the exit in a run with `roomsPerDeadEnd`. Routes share only the rooms where they split and meet.             |
| Dead end            | A room with one door that is neither the start nor the exit.                                                                                                |
| Focus piece         | The one piece a run builds every level around when `pieces.json` names it, with only one-door rooms around it.                                              |
| Generated level     | What the generator hands over: the pieces' map rows stitched into one, the legend, the placements in cells, and each room's piece (`GeneratedLevel`).       |
| Level               | A generated level composed into a map and world with the player in it, ready to play (`GameLevel`).                                                         |
| Seed                | The number a generated level is built from. The same seed always builds the same level.                                                                     |
| Run                 | Generated levels played one after another from level 1, each with more rooms, until the player dies. See `pieces.json`.                                     |
| Run seed            | The number a run's level seeds follow from. Each defeat starts a new run with the next run seed.                                                            |
| Defeat              | The player's death timer running out. It stops the world, and the game starts a new run.                                                                    |

## Audio

| Term           | Meaning                                                                                                   |
| -------------- | --------------------------------------------------------------------------------------------------------- |
| Sound patch    | jsfxr parameters describing one procedural effect. Rendered when content loads.                           |
| Sound buffer   | Immutable mono float samples and their sample rate. Shared until every playing voice finishes.            |
| Voice          | One sound buffer playing from its own sample position.                                                    |
| Mixer          | Adds active voices into the device buffer, interpolates sample rates, and clamps the sum.                 |
| Audio callback | The device thread that consumes playback commands and renders samples; it never accesses gameplay or Lua. |

Music authoring uses these terms:

| Term                 | Meaning                                                                                             |
| -------------------- | --------------------------------------------------------------------------------------------------- |
| Music instrument     | Named waveform and attack, decay, sustain, release, and gain settings.                              |
| Gate                 | How long a musical note is held before its release begins, measured in beats.                       |
| Phrase               | Reusable sequence of notes and rests.                                                               |
| Pattern              | A length in beats and the phrases assigned to tracks for that section.                              |
| Arrangement          | Ordered pattern names forming a complete song loop.                                                 |
| Track                | Named musical part assigned to one instrument; notes can overlap during release.                    |
| Music part           | A separately rendered track whose gain can change while it follows the shared arrangement position. |
| Bar                  | A musical grouping of beats; synchronized parts audition uses four beats per bar.                   |
| Quantized transition | A requested musical change scheduled at a beat or bar boundary on the audio clock.                  |
