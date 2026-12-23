# Content Format

The authoring reference for the files under `game/assets`. Room pieces place named definitions;
definitions configure engine components; machines and Lua activities decide what NPCs
do. Movement, combat and pathfinding stay in C++.

- Unknown fields are rejected, so misspellings are reported.
- Errors name the file and either a field path (`items.herb.maximumStack`, `map[2][7]`)
  or a line and column (`items.json: line 5, column 7: unknown field 'maximimStack'`).
- Every shared definition is validated, even when no level uses it.
- Catalogs, room pieces and Lua scripts load at startup. Debug builds also reload them
  while the game runs; see [Hot reload](#hot-reload).
- Units are pixels, seconds and pixels per second. Sprite regions are atlas pixels.

## Hot reload

Builds other than Release read `game/assets/` from the source tree, not the copy beside the
executable, and check it four times a second. Once a change has settled, the game loads
every catalog, room piece, script and the atlas again, and builds the level again from
the same seed. If anything fails,
the console shows the error and the game keeps running what it had. Otherwise the game
applies the new content without restarting:

- Actors and pickups are matched to their placements by `id`, which names the room, the
  definition and a count, such as `room3_zombie_1`. A kept one stays where it
  is, keeps what it was doing, and takes its new definition, spawn and patrol. Health is
  kept but capped at the new maximum.
- A new `id` spawns. An `id` gone from the level removes its actor or pickup. An actor
  killed or a pickup collected stays gone while its `id` remains.
- The player keeps their position, health and items, matched to items by name.
- Tiles broken in play stay broken. Machines resume in the state with the same name, or
  the first state, and every activity starts again under the new scripts.

The console reports what was kept, spawned and removed. F5 restarts the current level
from the same seed, keeping the player's health and items. F6 builds the current level
again from the next seed, also keeping health and items.

## Files

| File                                                                  | Holds                                          | Loader                                                                                                                        |
| --------------------------------------------------------------------- | ---------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| [`catalogs/pieces.json`](../game/assets/catalogs/pieces.json)         | Room size, legend, and how a run's levels grow | [`room_pieces.cpp`](../game/content/room_pieces.cpp), [`level_generator.cpp`](../core/src/level/level_generator.cpp)          |
| [`catalogs/pieces/*.json`](../game/assets/catalogs/pieces)            | One room piece each                            | [`room_pieces.cpp`](../game/content/room_pieces.cpp)                                                                          |
| [`catalogs/tiles.json`](../game/assets/catalogs/tiles.json)           | Tile size and tiles                            | [`tile_catalog.cpp`](../game/content/tile_catalog.cpp)                                                                        |
| [`catalogs/actors.json`](../game/assets/catalogs/actors.json)         | The player and every actor definition          | [`actor_catalog.cpp`](../game/content/actor_catalog.cpp), [`actor_definition.cpp`](../game/content/actor_definition.cpp)      |
| [`catalogs/animations.json`](../game/assets/catalogs/animations.json) | Animation sets                                 | [`animation_catalog.cpp`](../game/content/animation_catalog.cpp)                                                              |
| [`catalogs/machines.json`](../game/assets/catalogs/machines.json)     | NPC state machines                             | [`machine_catalog.cpp`](../game/content/machine_catalog.cpp)                                                                  |
| [`scripts/*.lua`](../game/assets/scripts)                             | Lua activities                                 | [`npc_script_catalog.cpp`](../game/content/npc_script_catalog.cpp), [`lua_npc_scripts.cpp`](../scripting/lua_npc_scripts.cpp) |
| [`scripts/presentation.lua`](../game/assets/scripts/presentation.lua) | Effects that answer world events               | [`lua_presentation_script.cpp`](../scripting/lua_presentation_script.cpp)                                                     |
| [`catalogs/items.json`](../game/assets/catalogs/items.json)           | Inventory items                                | [`item_catalog.cpp`](../game/content/item_catalog.cpp)                                                                        |
| [`catalogs/pickups.json`](../game/assets/catalogs/pickups.json)       | World pickups                                  | [`pickup_catalog.cpp`](../game/content/pickup_catalog.cpp)                                                                    |
| [`catalogs/exits.json`](../game/assets/catalogs/exits.json)           | Exit bodies and sprites                        | [`exit_catalog.cpp`](../game/content/exit_catalog.cpp)                                                                        |
| [`catalogs/hud.json`](../game/assets/catalogs/hud.json)               | HUD icon regions                               | [`hud_catalog.cpp`](../game/content/hud_catalog.cpp)                                                                          |
| [`catalogs/sounds.json`](../game/assets/catalogs/sounds.json)         | Procedural sound patches                       | [`sound_catalog.cpp`](../game/content/sound_catalog.cpp)                                                                      |
| [`catalogs/music.json`](../game/assets/catalogs/music.json)           | Background song selection or silence           | [`music_song.cpp`](../game/content/music_song.cpp)                                                                            |
| [`catalogs/camera.json`](../game/assets/catalogs/camera.json)         | Camera dead zone                               | [`camera_settings.cpp`](../game/content/camera_settings.cpp)                                                                  |

Every catalog is required, even when empty. Every sprite region, frame and icon must lie
inside the atlas.

## Run

A run is endless. It starts at level 1, and each exit leads to the next level. When the
player dies, the run starts again at level 1 with full health, no items and a new run
seed. Each level's seed follows from the run seed and the level number, so a run seed
always gives the same levels. The `run` block of [`pieces.json`](#room-pieces) says how
the levels grow:

```json
"run": { "firstRooms": 7, "roomsPerLevel": 3, "maxRooms": 18, "roomsPerDeadEnd": 5 }
```

| Field              | Required | Meaning                                                                                                    |
| ------------------ | -------- | ---------------------------------------------------------------------------------------------------------- |
| `firstRooms`       | Yes      | How many rooms level 1 has, from 2 up to `maxRooms`.                                                       |
| `roomsPerLevel`    | Yes      | How many rooms each later level adds. Zero or more.                                                        |
| `maxRooms`         | Yes      | The most rooms a level has, from 2 up to the number of slots.                                              |
| `roomsPerDeadEnd`  | Routes   | Lays levels out as separate routes, with one dead end for every this many rooms, rounded down. At least 1. |
| `mainRoutePercent` | Branches | The share of a level's rooms on the main route from the start to the exit, 1 to 100. At least 2 rooms.     |
| `sideBranchRooms`  | Branches | The most rooms a side branch runs away from the main route. At least 1.                                    |
| `grid`             | No       | The grid of room slots, `[columns, rows]`. Defaults to `[9, 7]`.                                           |
| `focusPiece`       | No       | The name of one piece that every level is built around instead. See [Focus piece](#focus-piece).           |

A run lays its levels out in one of two ways, and gives the settings of that one only:
`roomsPerDeadEnd` for routes, or `mainRoutePercent` and `sideBranchRooms` for branches.

With **routes**, the start, the exit and the dead ends each have one door. The start opens
into a room where two or three routes split, and they meet again in the room before the
exit. The routes share no other room and have no doors between them. A route has at least
one room of its own, and the rest are dealt out at random, so routes differ in length. The
dead ends open off rooms on the routes, at most one to a room. They take pieces that place
a pickup, except the last when there are two or more, which takes any piece.

The rooms left after the start, the exit and the dead ends decide how many routes a level
has: two for 4, 6, 8 or 10, and three for 9 or for 11 or more. A run is rejected if one of
its levels leaves any other number.

With **branches**, the rooms grow from the centre slot of the grid, each new room opening
off one room already placed and touching no other, so they form branching corridors
without another way round. The start is the centre room. The main route grows first, one room after
another, and its last room is the exit. The other rooms then grow as side branches off any
room but the exit, none more than `sideBranchRooms` rooms from the main route.

A seed whose exit the player cannot reach is skipped for the next one, up to 100 seeds,
and the level keeps the seed it settled on. A hot reload keeps that seed, and an edit
that cuts off its exit is rejected like any other failed reload.
Each room takes a random piece of its role whose doors are exactly the room's, flipped
if the piece allows it. The pieces are copied onto one map with neighbours sharing the
wall between them, and empty slots are filled with the start piece's corner tile. Each piece's placements move with it,
so the level has the start piece's player spawn, the exit piece's exit, and every
piece's actors and pickups. Coordinates start at the top-left, with Y pointing down. A
pickup falls until it rests on a tile, and falls again if that tile breaks.

### Focus piece

A `run` with a `focusPiece` builds every level around that one piece, for playing it on
its own, as in an A/B playtest. The piece sits unflipped in the centre slot, and each of
its doors leads to a one-door room: a start piece's room leads to an exit, an exit's
room comes from a start, and any other piece is entered from a start room and leaves to
an exit room. A piece with one door gets a start room with a second door that leads on
to the exit. Every other door ends in a one-door room of its own. Only the focus piece
places actors and pickups; the other rooms bring only their tiles, the player spawn and
the exit. The seed picks which doors lead in and out and which pieces fill the other
rooms, and the level number changes nothing.

## Room pieces

`catalogs/pieces.json` describes every piece, and each piece is its own file in
`catalogs/pieces/`, named after the file: `pieces/hall.json` is the piece `hall`. The
loader reads the folder in file-name order.

```json
{
  "roomSize": [20, 12],
  "run": {
    "firstRooms": 7,
    "roomsPerLevel": 3,
    "maxRooms": 18,
    "roomsPerDeadEnd": 5
  },
  "tileLegend": { ".": "empty", "#": "stone" }
}
```

| Field        | Meaning                                                                              |
| ------------ | ------------------------------------------------------------------------------------ |
| `roomSize`   | Every piece's size in cells: an even width of at least 8 and a height of at least 6. |
| `run`        | How many rooms each level of a [run](#run) has.                                      |
| `tileLegend` | One-character map symbols to tile names in `tiles.json`, with a symbol for `empty`.  |

```json
{
  "role": "corridor",
  "doors": ["left", "right"],
  "map": ["####################", "#..................#", "..."],
  "actors": [
    {
      "id": "zombie_1",
      "definition": "zombie",
      "spawn": [4, 10],
      "patrol": { "first": [2, 10], "second": [9, 10] }
    }
  ],
  "pickups": [{ "id": "ammo_1", "definition": "ammo", "spawn": [12, 10] }]
}
```

A piece file has `role`, `doors`, optional `mirror` (default `true`), `map`, the piece's
rows, and the placements below.

A piece's `role` is `start`, `exit`, `corridor`, `shaft` or `arena`. Its `doors` list
some of `left`, `right`, `up` and `down`. Side doors are three cells tall and stand on
the bottom row; doors above and below are four cells wide and centred. A piece's edges
are the `empty` symbol on its doors and solid everywhere else. With `mirror`, the
generator may also flip the piece left to right, placements included.

| Placement     | Fields                                                                                                                                                                               |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `playerSpawn` | A cell. Required on a `start` piece, allowed on no other.                                                                                                                            |
| `exit`        | `definition` from `exits.json`; `spawn`; optional `requirement` (`item`, positive `quantity`) and `consumeItem` (default `false`). Required on an `exit` piece, allowed on no other. |
| `actors`      | `id`; `definition` from `actors.json`; `spawn`; optional `patrol` with `first` and `second`.                                                                                         |
| `pickups`     | `id`; `definition` from `pickups.json`; `spawn`.                                                                                                                                     |

Every cell is `[column, row]` inside the piece, counted from its top-left. An `id` is
nonempty and unique among the piece's actors and pickups; the generator prefixes it with
the room, as in `room3_zombie_1`.

When content loads, every piece's placements are checked on the piece alone, and again
mirrored when `mirror` allows it. An actor's spawn and patrol ends, and a pickup's spawn,
must not overlap a blocked tile. A walker's spawn and patrol ends need ground under them.
A climber may instead spawn in a cell under a climbable ceiling or beside a climbable
wall, and starts holding it, the ceiling first; its patrol ends may be on a wall or ceiling. An actor with a `patrol` must be able
to reach both its ends from its spawn. A flyer must spawn in open air, with no blocked tile
right under it. Errors name the piece, `mirrored` when it is the flipped copy, and the placement's
`id`. Every pickup must be within the player's reach, or rest on a breakable tile that
drops it within reach; the content tests check this. Every placed NPC must be one
the player can fight: the player can reach it, shoot it from somewhere they can stand (in
sight, in the range of any gun in `items.json`, through nothing but tiles the shot breaks), or it can reach
somewhere the player can stand. Grass blocks sight, so an NPC hidden in grass the player
can never reach must be able to come out to them; the content tests check this as well. No spot the player can reach may
cut them off from the exit, so a pit or ledge they can fall to needs a way back up that
navigation can plan: a step one tile up, or two tiles up from a ledge with a free column
before the next one and nothing above the takeoff. The content tests check this too, in
levels built around each piece, and name the piece and the cell the player is trapped in.
No two NPCs in a piece may spawn within 3 cells of each other, so fights do not start
clumped; the content tests check this and name the piece and both NPCs.
Start pieces place no NPCs, so a level never opens with an enemy beside the player;
the content tests check this and name the piece.

Each room needs a piece of its role with exactly its doors, so the shipped catalog
covers every door set a room can have; a level that has a room no piece fits fails to
build and names the doors. Tests check that the player can
walk and jump through every shipped piece from each of its doors to each other.

## Tiles

`tiles.json` has `tileSize`, the side of a tile in world pixels (16), and `tiles`, by name.

| Field            | Required | Meaning                                                                                                                                                                                                                                                                                                                       |
| ---------------- | -------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `blocksMovement` | Yes      | Solid to bodies.                                                                                                                                                                                                                                                                                                              |
| `blocksSight`    | Yes      | Stops NPC sight.                                                                                                                                                                                                                                                                                                              |
| `sprite`         | \*       | `{ "position": [x, y] }`; the region is one tile square. `empty` has none.                                                                                                                                                                                                                                                    |
| `climbable`      | No       | A climber can grip its walls and underside. Map edges never are.                                                                                                                                                                                                                                                              |
| `breaksInto`     | No       | The tile it becomes when a `breaksTiles` shot hits it. Chain tiles to break in stages.                                                                                                                                                                                                                                        |
| `touchDamage`    | No       | Hurts whoever touches it: `damage` (1), `lift` (0, the upward knockback speed), `repeatSeconds` (1, how long after any hurt it can hurt again) and `height` (16, the pixels up from the tile's bottom that hurt, at most the tile size). The tile must not block movement. Navigation never stands in it or moves through it. |

\* Required on every tile but `empty`, which must allow movement and sight. Speeds and
jump heights are tuned for 16-pixel tiles.

## Actors

```json
{
  "player": "hero",
  "actors": {
    "hero": {
      "bodySize": [12, 20],
      "team": "player",
      "health": 3,
      "inventorySlots": 6,
      "startingItems": [{ "item": "pistol" }, { "item": "ammo", "quantity": 12 }],
      "animations": "player",
      "movement": { "platformer": {} }
    },
    "bat": {
      "bodySize": [12, 8],
      "team": "enemy",
      "health": 1,
      "animations": "bat",
      "spriteAnchor": "center",
      "movement": { "flying": { "speed": 40 } },
      "senses": { "noticeDistance": 60 },
      "machine": "pursuer",
      "primaryAttack": { "bite": {} }
    }
  }
}
```

`player` names the player's definition, which needs `health` and `inventorySlots` and
no `senses`. Its `startingItems` are in the bag when a run starts and again after a
defeat; a starting gun is carried, not equipped.

| Field             | Meaning                                                                                                                   |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------- |
| `bodySize`        | Required. The collider.                                                                                                   |
| `team`            | `player`, `enemy` or `neutral` (default). Attacks need a non-neutral team.                                                |
| `facing`          | `left` or `right` (default).                                                                                              |
| `animations`      | A set in `animations.json`.                                                                                               |
| `spriteAnchor`    | `feet` (default) or `center`.                                                                                             |
| `health`          | Positive.                                                                                                                 |
| `inventorySlots`  | Positive.                                                                                                                 |
| `startingItems`   | The player only. A list of `{ "item", "quantity" }` from `items.json`, quantity 1 when left out. They must fit the bag.   |
| `movement`        | Required. An object with one key: `platformer`, walking and jumping, or `flying`.                                         |
| `surfaceClimb`    | Climbing walls and ceilings. Needs platformer movement.                                                                   |
| `senses`          | Makes the actor an NPC. Needs `machine`.                                                                                  |
| `machine`         | A machine in `machines.json`. Needs `senses`.                                                                             |
| `primaryAttack`   | An attack: an object with one key, `bite`, `ranged`, `contact` or `pounce`. Pressed by the left mouse button or a script. |
| `secondaryAttack` | A second attack, the same way. Pressed by the right mouse button or a script. At most one of the two is a pounce.         |

A component object may leave out any field to keep its default, so `{}` is all defaults.
Where a field takes one of several forms, as `movement`, the attacks and positions do, the
key names the form and its value is that form's object.

| Component        | Fields (default)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| ---------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `platformer`     | `maximumSpeed` (100), `groundAcceleration` (800), `airAcceleration` (400), `groundDeceleration` (1000), `groundTurnAcceleration` (1200, while pressing against the way it moves on the ground), `jumpSpeed` (240), `gravity` (800), `jumpReleaseGravity` (1600), `maximumFallSpeed` (600), `coyoteDuration` (0.1), `jumpBufferDuration` (0.1), `grabsLedges` (false; the player has true), `ledgeHangDuration` (0.2, how long toward must be held before a hang climbs), `ledgeClimbDuration` (0.15) |
| `flying`         | `speed` (60)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| `surfaceClimb`   | `speed` (60)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| `senses`         | `noticeDistance` (96), `targetMemoryDuration` (1.5), `searchDuration` (2), `standoffDistance` (48)                                                                                                                                                                                                                                                                                                                                                                                                   |
| attack `bite`    | `damage` (1), `hitboxSize` ([10, 8]), `reach` (4), `windupDuration` (0.12), `activeDuration` (0.08), `recoveryDuration` (0.3)                                                                                                                                                                                                                                                                                                                                                                        |
| attack `ranged`  | `damage` (1), `projectileSize` ([4, 2]), `projectileSpeed` (180), `projectileLifetime` (2), `shootDuration` (0.15), `recoveryDuration` (0.2), `breaksTiles` (false), `projectilesPerShot` (1), `spreadDegrees` (0, fanned evenly across), `pierces` (false: passes through each opponent it hits, stopping only at a tile), `sprite`                                                                                                                                                                 |
| attack `contact` | `damage` (1), `knockback` (none): `speed` (150), `lift` (120), the push away from the attacker and the lift, in pixels per second. Damages while held.                                                                                                                                                                                                                                                                                                                                               |
| attack `pounce`  | `damage` (1), `knockback` (none), `speed` (200), `lift` (120), `range` (64), `recoveryDuration` (0.5). Needs `platformer`; damages while in the air.                                                                                                                                                                                                                                                                                                                                                 |

A `sprite`, here and for items, pickups and exits, has `position` and `size`, the atlas
region, and `anchor`, `feet` (default) or `center`. A sprite draws at its region's size:
one atlas pixel is one world pixel. To change how big something looks, change the art.

## State machines

`machines.json` holds machines by name. A machine's first state is the one an NPC starts in.

```json
"pursuer": {
  "states": [
    { "name": "patrol", "does": { "script": "common", "activity": "patrol" } },
    { "name": "chase", "does": { "script": "common", "activity": "chase" } }
  ],
  "transitions": [
    { "from": "patrol", "to": "chase", "when": { "targetKnown": true } },
    { "from": "chase", "to": "patrol", "when": { "targetKnown": false }, "after": 0.5 }
  ]
}
```

| Field   | Meaning                                                                                             |
| ------- | --------------------------------------------------------------------------------------------------- |
| `name`  | The state's name, unique in the machine.                                                            |
| `does`  | The Lua activity it runs: `script`, a file in `game/assets/scripts` without `.lua`, and `activity`. |
| `from`  | A state, or a list of states for one transition from each.                                          |
| `to`    | The state to enter.                                                                                 |
| `when`  | [Facts](#facts) or [script facts](#script-facts) and the value each must have. Empty always holds.  |
| `after` | Optional seconds every condition must hold before the transition fires.                             |

From one state, the first transition in the list whose conditions have held long enough
fires.

### Facts

| Fact                           | True when                                                          | Notes                                                                               |
| ------------------------------ | ------------------------------------------------------------------ | ----------------------------------------------------------------------------------- |
| `targetKnown`                  | The NPC remembers a living target.                                 | Sight, a hit or a heard noise refreshes it; it lasts `targetMemoryDuration`.        |
| `targetVisible`                | The NPC sees the target.                                           | Within `noticeDistance` with clear line of sight.                                   |
| `targetInPrimaryRange`         | The visible target is where the primary attack can hit it.         | Bite: in its hitbox. Ranged: visible. Contact: overlapping. Pounce: within `range`. |
| `primaryReady`                 | The primary attack can start now.                                  | Contact is always ready.                                                            |
| `primaryActive`                | The primary attack is doing its damage.                            | Bite active, shooting, contact held, or pouncing in the air.                        |
| `targetInSecondaryRange`       | As `targetInPrimaryRange`, for the secondary attack.               |                                                                                     |
| `secondaryReady`               | As `primaryReady`, for the secondary attack.                       |                                                                                     |
| `secondaryActive`              | As `primaryActive`, for the secondary attack.                      |                                                                                     |
| `targetWithinStandoffDistance` | The remembered target is nearer than `standoffDistance`.           | Measured to its last known feet.                                                    |
| `heardLanding`                 | The NPC heard an opponent land on its ground run.                  | For one update.                                                                     |
| `heardShot`                    | The NPC heard an opponent shoot from its ground run.               | For one update.                                                                     |
| `recentlyHit`                  | The NPC took damage in the last 2 s.                               | A living opponent that hit it is remembered as its target meanwhile.                |
| `targetOnSameSurface`          | The NPC can reach its grounded target without leaving its surface. | A climber may use walls and ceilings. Ignores distance and sight.                   |
| `targetWithinNoticeDistance`   | The remembered target is within `noticeDistance`.                  | Ignores ground and sight.                                                           |
| `movementBlocked`              | The NPC hit a wall, or its ledge guard stopped it.                 | From the last movement update.                                                      |
| `hasPatrol`                    | The NPC has a patrol.                                              |                                                                                     |
| `searches`                     | `searchDuration` is positive.                                      |                                                                                     |
| `searchTimeUp`                 | The time in this state has reached `searchDuration`.               |                                                                                     |

### Lua activities

A script returns `{ activities = { name = { enter, update, exit } }, facts = { ... } }`.
`update` and `description`, nonempty text saying what the activity does and when it
runs, are required, and `enter` and `exit` are optional. Each hook gets `self`, a table
kept for the visit, and a snapshot. `update` also gets the step in seconds, and returns a
command or `nil`. Every hook gets `memory` last: one table per NPC and script, kept across
states, which the script's facts share. [`common.lua`](../game/assets/scripts/common.lua) has `idle`, `patrol`, `chase`,
`attack`, `search`, `retreat` and `watch`.

| Snapshot                 | Meaning                                                                                                                                                                                          |
| ------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `feet`, `center`         | The NPC's feet and body centre.                                                                                                                                                                  |
| `health`                 | `current` and `maximum`, when the NPC has health.                                                                                                                                                |
| `carried`                | The bag's items by name in `items.json`, each with the quantity carried; empty without a bag.                                                                                                    |
| `equipped`               | The name of the gun in use from the bag; `nil` when no gun is in use.                                                                                                                            |
| `targetFeet`             | The target's known feet, while it is known.                                                                                                                                                      |
| `lastKnownTargetFeet`    | Where the target was last seen or heard; `{0, 0}` before any.                                                                                                                                    |
| `targetCenter`           | The living target's body centre now, seen or not.                                                                                                                                                |
| `targetKind`             | The living target's name in `actors.json`, such as `bat` or `player`.                                                                                                                            |
| `patrol`                 | `firstFeet`, `secondFeet` and `headingToSecond`, when the NPC has a patrol.                                                                                                                      |
| `footing`                | `left` and `right`: whether a walker could stand a body width that way.                                                                                                                          |
| `facts`                  | The [facts](#facts).                                                                                                                                                                             |
| `stateElapsed`           | Seconds in this state.                                                                                                                                                                           |
| `routeStatus`            | `found`, `unreachable` (the route ends as close to the goal as the NPC can get) or `deferred` (the engine is still working it out); `nil` before any route or after `clearRoute`.                |
| `routeComplete`          | Whether the last route asked for has been followed to its end.                                                                                                                                   |
| `exitFeet`               | The level exit's feet, once the NPC has entered the exit's room.                                                                                                                                 |
| `pickups`                | Every pickup in a room the NPC has entered: `feet`, `item` (its name in `items.json`), `quantity`, and `breakableBelow`, the center of the breakable tile the pickup rests on (`nil` otherwise). |
| `unexploredDoors`        | For each door from a room the NPC has entered into one it has not, the feet of the place to stand nearest the doorway on the far side.                                                           |
| `roomsToUnexploredDoors` | For each of `unexploredDoors`, in the same order, how many entered rooms the NPC walks through after its own to reach that door: 0 when the door leads out of the room it stands in.             |
| `shots`                  | Each shot from an opposing team that the NPC sees within `noticeDistance`: its `center` and `velocity` in pixels per second.                                                                     |
| `ceilingAbove`           | The underside of the nearest solid tile straight above the NPC's centre; `nil` when none.                                                                                                        |

| Command                                          | Meaning                                                                          |
| ------------------------------------------------ | -------------------------------------------------------------------------------- |
| `direction`, `aimDirection`                      | Movement and aim, as vectors.                                                    |
| `jumpPressed`, `jumpHeld`                        | Jump input.                                                                      |
| `primaryAttackPressed`, `secondaryAttackPressed` | Use that attack: bite, shoot or pounce on the press, or hold for contact damage. |
| `climbGrip`                                      | `"hold"`, `"release"` or `"keep"` (default).                                     |
| `avoidLedges`                                    | Stop a walker at a ledge.                                                        |
| `routeTo`                                        | Follow a route to a point; the engine plans and moves.                           |
| `aimAt`                                          | Aim at a point from the body centre, where shots leave.                          |
| `clearRoute`                                     | Drop the current route.                                                          |
| `turnPatrol`                                     | Head for the patrol's other end.                                                 |
| `useItem`                                        | Use an item from the bag by its name in `items.json`, as the player would.       |

Positions are `vec2` values, made with `vec2(x, y)`. They have `x` and `y`, `+`, `-`,
`*` and `/` by a number, `==`, `tostring`, and the methods `length()`, `distance(v)`,
`distanceSquared(v)` and `dot(v)`. A command's vectors also accept `{x, y}` tables. Scripts
have the base, math, string and table libraries.

### Script facts

A script's optional `facts` table names yes-or-no questions its machine's transitions may
ask beside the [facts](#facts), such as the bot's `targetClosingIn`. Each is
`function(memory, snapshot, step)` returning `true` or `false`. Every update, before the
machine chooses a state, each fact of every script the machine's states use runs once, in
name order, and its answer also appears in `snapshot.facts`. A fact may keep what it needs
in `memory`, such as the last distance to the target or how long a state has run this
approach. A fact cannot share a name with an engine fact, and two scripts of one machine
cannot declare the same fact.

A behaviour moves from one actor to another as a state: copy its activity and the facts
its transitions ask into the other actor's script, then add the state and its transitions
to that actor's machine.

## Presentation script

`presentation.lua` returns a table of hooks, one per kind of world event. After each
simulation step the game calls the hook for each event that happened and applies the
effects it returns; `nil` asks for nothing. The script decides the feel; the engine owns
what each effect is.

```lua
return {
    onKnockback = function(event)
        if event.actor ~= "player" then return nil end
        return { shake = { duration = 0.15, magnitude = 2 } }
    end,
}
```

| Hook          | When                      |
| ------------- | ------------------------- |
| `onLanding`   | A platformer actor lands. |
| `onShot`      | A ranged weapon fires.    |
| `onKnockback` | A hit throws its target.  |

An `event` has `kind` (`landing`, `shot` or `knockback`), `actor` (`player` or `npc`),
`feet`, a `vec2`, and `velocity`, the knockback's throw and otherwise zero.

| Effect  | Fields                                                                                                                                                                |
| ------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `shake` | `duration` and `magnitude` in seconds and pixels, both positive; a new shake replaces the current one. Only the drawn view moves; aim and the camera's follow do not. |

An unknown hook or effect, a wrong type or a non-positive number is rejected and reported
like an activity error, and the event has no effect.

## Animation sets

`animations.json` holds sets by name. A set holds any of these clips; only `idle` is
required. Each frame the game goes down the table and shows the first clip whose state
holds and that the set has, so a missing clip falls through to the next row: a jump with no
`jump` clip shows `fall`, a bite with no `bite` clip shows whatever the body is doing.

| Priority | Clip     | Shown while                                 |
| -------- | -------- | ------------------------------------------- |
| 1        | `death`  | Dying.                                      |
| 2        | `pounce` | A pounce is in the air.                     |
| 3        | `bite`   | A bite is winding up, active or recovering. |
| 4        | `shoot`  | A ranged weapon is in its shoot phase.      |
| 5        | `jump`   | Airborne and rising.                        |
| 6        | `fall`   | Airborne.                                   |
| 7        | `move`   | On the ground and moving.                   |
| 8        | `idle`   | Always; required.                           |

```json
"move": {
  "frames": [{ "position": [64, 0], "size": [32, 24] }, { "position": [96, 0], "size": [32, 24] }],
  "frameDuration": 0.16,
  "looping": true
}
```

| Field           | Meaning                                                                       |
| --------------- | ----------------------------------------------------------------------------- |
| `frames`        | At least one atlas region, played in order. Every frame in a set is one size. |
| `frameDuration` | Seconds per frame. Positive.                                                  |
| `looping`       | Whether the clip repeats; otherwise it holds its last frame.                  |

## Items

```json
"health_potion": {
  "name": "Health potion",
  "icon": { "position": [16, 216], "size": [16, 16] },
  "maximumStack": 5,
  "effect": "heal",
  "effectAmount": 2
}
```

| Field          | Meaning                                      |
| -------------- | -------------------------------------------- |
| `name`         | The label shown in the HUD.                  |
| `icon`         | A [sprite](#actors), drawn in the inventory. |
| `maximumStack` | Positive.                                    |
| `effect`       | `none` (default) or `heal`.                  |
| `effectAmount` | Zero for `none`, positive for `heal`.        |
| `weapon`       | Optional; makes the item a gun, below.       |

A gun names the item it spends as `ammo` and its shot as a [`ranged` attack](#actors):

```json
"shotgun": {
  "name": "Shotgun",
  "icon": { "position": [144, 240], "size": [16, 16] },
  "maximumStack": 1,
  "weapon": {
    "ammo": "ammo",
    "ranged": { "projectilesPerShot": 5, "spreadDegrees": 30, "projectileLifetime": 0.3 }
  }
}
```

A gun has no other `effect`, and its `ammo` must be another item in `items.json`. A gun put
away before it has recovered keeps that recovery until it is drawn again, and a pickup of a gun already in the bag
gives only its ammo.

Saves, if added, should store item names: item IDs are assigned at load and can change.

## Pickups

```json
"medicine_box": { "item": "health_potion", "quantity": 2, "bodySize": [16, 16] }
```

| Field      | Meaning                                                               |
| ---------- | --------------------------------------------------------------------- |
| `item`     | An item in `items.json`.                                              |
| `quantity` | Positive.                                                             |
| `ammo`     | Optional, gun pickups only: how much of the gun's ammo comes with it. |
| `bodySize` | The collider the player touches to collect it.                        |
| `sprite`   | Optional; without one, the pickup draws its item's icon.              |

## Exits

```json
"bunker_door": { "bodySize": [16, 32], "sprite": { "position": [48, 216], "size": [16, 32] } }
```

`bodySize` and `sprite` are required. The requirement and consumption belong to a room
piece file's [`exit`](#room-pieces). Every exit leads to the next level of the
[run](#run).

## HUD icons

`hud.json` has the regions `fullHeart`, `emptyHeart` and `bag`, each with `position` and
`size`. The HUD draws them all at one size.

## Camera

`camera.json` holds `deadZone`, the part of the 320 by 180 view the player moves in
before the camera follows.

```json
{ "deadZone": [80, 45] }
```

## Sound effects

`catalogs/sounds.json` is required, even if it contains only `{"sounds": {}}`.
Each name maps to a jsfxr parameter object; omitted parameters use jsfxr defaults.
Unknown fields are errors. Copy a JSON patch from [jsfxr](https://sfxr.me/) into a
named entry:

```json
{
  "sounds": {
    "shot": {
      "wave_type": 0,
      "p_env_attack": 0,
      "p_env_sustain": 0.08,
      "p_env_decay": 0.18,
      "p_base_freq": 0.65,
      "p_freq_ramp": -0.45,
      "sound_vol": 0.2
    }
  }
}
```

The waveform is 0 for square, 1 for the jsfxr saw, 2 for sine, or 3 for noise.
The parameter values are jsfxr slider values, not seconds or hertz.

| Parameters                                     | Range and meaning                                                                                                      |
| ---------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- |
| `p_env_attack`, `p_env_sustain`, `p_env_decay` | [0, 1]; each stage lasts floor(value squared times 100,000) ticks at 44,100 Hz. At least one stage must last a sample. |
| `p_env_punch`                                  | [0, 1]; sustain punch.                                                                                                 |
| `p_base_freq`, `p_freq_limit`                  | [0, 1]; initial pitch and optional lower cutoff.                                                                       |
| `p_freq_ramp`, `p_freq_dramp`                  | [-1, 1]; frequency slide and its acceleration.                                                                         |
| `p_vib_strength`, `p_vib_speed`                | [0, 1]; vibrato depth and speed.                                                                                       |
| `p_arp_mod`, `p_arp_speed`                     | Amount [-1, 1], speed [0, 1]; one pitch change.                                                                        |
| `p_duty`, `p_duty_ramp`                        | Duty [0, 1], sweep [-1, 1].                                                                                            |
| `p_repeat_speed`                               | [0, 1]; retrigger pitch controls, with zero disabling repeat.                                                          |
| `p_pha_offset`, `p_pha_ramp`                   | [-1, 1]; phaser offset and sweep.                                                                                      |
| `p_lpf_freq`, `p_lpf_resonance`, `p_hpf_freq`  | [0, 1]; low-pass cutoff, resonance, and high-pass cutoff.                                                              |
| `p_lpf_ramp`, `p_hpf_ramp`                     | [-1, 1]; filter sweeps.                                                                                                |
| `sound_vol`                                    | [0, 1]; gain is exp(value) minus one. Keep it low enough for overlapping sounds.                                       |
| `sample_rate`                                  | 44,100 (default), 22,050, or 11,025 Hz.                                                                                |
| `sample_size`                                  | 8 (default) or 16; accepted export metadata. Playback uses unquantised floats.                                         |
| `oldParams`                                    | Must be true when supplied; identifies the jsfxr slider parameter format.                                              |

All numeric parameters must be finite. Noise renders with a fixed seed, so loading
or reloading a patch produces the same samples. Patches are prepared in memory
when content loads; they require no WAV files.

Presentation hooks request sounds by name:

```lua
return {
    onShot = function()
        return { sound = { name = "shot" } }
    end,
}
```

A sound can accompany `shake` in the same returned table. `sound` accepts only
`name`, a non-empty string in the loaded sound catalog. The name is checked when
the hook returns, including dynamically constructed names. An invalid name or
malformed effect is reported with the script source and hook, and the returned
effects are ignored. Content validation exercises the shipped hooks; loading a
Lua function alone cannot validate all names it might construct later.

Editing a patch or the presentation script triggers the normal debug hot reload.
A failed patch load keeps the running content. Old sounds finish using their old
samples while subsequent events use the new ones. Music sequencing and an in-game
patch editor are outside this first audio milestone.

## Music authoring

Music is authored as JSON under `game/assets/music/`. The first example,
[`first-loop.json`](../game/assets/music/first-loop.json), is an eight-bar loop at
120 beats per minute, with bass, melody, and percussion. The game selects its background loop through `catalogs/music.json`:

```json
{ "song": "first-loop" }
```

The name selects `music/first-loop.json`. Set `song` to `null` to disable music.
Names use letters, digits, hyphens, and underscores. The selected song renders
at content load, and starts automatically through the game's existing audio
device. Debug hot reload updates music along with the other content; invalid
content preserves the previous loop. Music continues during pauses and level
changes. Unchanged rendered music keeps its playback position across reloads;
changed music restarts from the beginning without stopping effects.

The standalone tool auditions songs independently of the game's selection.

A song has six required fields:

| Field         | Meaning                                                             |
| ------------- | ------------------------------------------------------------------- |
| `tempo`       | Beats per minute, from 20 to 400. A beat is a quarter note.         |
| `instruments` | Named procedural instruments.                                       |
| `tracks`      | Track names mapped to instrument names.                             |
| `phrases`     | Named sequences of notes and rests.                                 |
| `patterns`    | Pattern lengths in beats, and track names mapped to phrase names.   |
| `arrangement` | Pattern names in playback order. The whole arrangement is the loop. |

For example:

```json
{
  "tempo": 120,
  "instruments": {
    "soft": { "wave": "triangle", "gain": 0.2, "release": 0.1 }
  },
  "tracks": { "bass": "soft" },
  "phrases": {
    "root": {
      "notes": [
        { "pitch": "C2", "beats": 1, "gate": 0.75 },
        { "pitch": "rest", "beats": 1 }
      ]
    }
  },
  "patterns": { "opening": { "beats": 2, "tracks": { "bass": "root" } } },
  "arrangement": ["opening", "opening"]
}
```

A note's `beats` determines when the next entry starts. Its optional `gate`
determines how many beats the note is held before release; it defaults to
`beats` and must not exceed it. A long duration holds one note without
retriggering. `volume` defaults to 1 and ranges from 0 to 1. `rest` advances
musical time without triggering a note; previous release tails can still be
heard. Pitch names use uppercase letters, optional `#` or `b`, and an octave,
such as `C4`, `F#3`, and `Bb2`. A4 is 440 Hz. Pitches above the output frequency
limit are rejected. Beats and gates must be at least 1/64 beat.

Each track plays one phrase per pattern. Missing tracks and any unused time
at the end of a shorter phrase produce no new notes. A phrase cannot exceed its
pattern. A new note retriggers its oscillator and envelope; previous notes may
still be releasing. Shared phrases can appear on different tracks and in
multiple patterns. Every reference and definition is validated, including unused
ones. Songs support up to 32 tracks and at most 120 seconds per arrangement.

Instruments are independent of jsfxr sound-effect patches:

| Field     | Default | Meaning                                                                    |
| --------- | ------- | -------------------------------------------------------------------------- |
| `wave`    | `sine`  | `sine`, `triangle`, `square`, or deterministic `noise`.                    |
| `attack`  | 0.01    | Seconds rising from silence to full level.                                 |
| `decay`   | 0.08    | Seconds falling from full level to sustain.                                |
| `sustain` | 0.65    | Held level, from 0 to 1.                                                   |
| `release` | 0.08    | Seconds falling from the current envelope level to silence after the gate. |
| `gain`    | 0.2     | Instrument output level, from 0 to 1.                                      |

Attack, decay, and release each range from 0 to 5 seconds. Zero skips that stage.
Tune gains to leave room for track sums; the final output clamps to [-1, 1].

### Audition and preview

Build the `advanced_platformer_music` target, then run from the project root:

```sh
cmake --build --preset mac-debug --target advanced_platformer_music
build/mac-debug/advanced_platformer_music game/assets/music/first-loop.json
build/mac-debug/advanced_platformer_music game/assets/music/first-loop.json --watch
build/mac-debug/advanced_platformer_music game/assets/music/first-loop.json --solo bass --loop
build/mac-debug/advanced_platformer_music game/assets/music/first-loop.json --pattern opening --loop
build/mac-debug/advanced_platformer_music game/assets/music/first-loop.json --output build/first-loop.wav
```

Without options, the tool plays one arrangement and exits. `--loop` repeats
until Ctrl-C. `--watch` also repeats and prepares changed JSON while the current
loop plays. A valid change restarts playback from the beginning; an invalid
change reports a diagnostic and keeps the previous loop. `--solo` selects a
track and `--pattern` selects a section; they also work with `--watch` and
`--output`. Reload is intended for auditioning and can have a discontinuity.

`--output` exports one complete loop as a mono 44,100 Hz float WAV without
opening an audio device. It cannot be combined with `--loop` or `--watch`.
WAV is a disposable listening preview; JSON remains the authored source.
The renderer wraps release tails past the arrangement end into its beginning,
so the preview represents a repeating loop, including those tails on its first
play. For rendering, timing, and playback ownership, see
[Audio](ARCHITECTURE.md#audio).

### Synchronized parts audition

`encounter-parts.json` is a two-bar composition with a continuous drum backing,
a low, heavy NPC motif and a higher, quicker NPC motif. They share the same
harmonic progression. Audition its parts from the project root:

```sh
build/mac-debug/advanced_platformer_music game/assets/music/encounter-parts.json --parts backing
```

The named backing starts immediately and stays active. All other tracks start
muted. Type a command and press Enter:

```text
on npc_heavy
on npc_light
off npc_heavy
off npc_light
quit
```

Each accepted change begins at the next four-beat bar and fades over 50 ms.
Every track follows the same arrangement position, including while muted;
activating a track joins the current musical position rather than restarting it.
Multiple changes before a boundary use the latest requested state for each
track. Repeating the same pending request does not delay it. Requests consumed
exactly at a bar boundary take effect at the following bar. Timing uses the audio
device clock, independently of when terminal input arrives.

`--parts` loops automatically and can use `--pattern` to audition one section.
It cannot be combined with `--solo`, `--watch`, or `--output`. Unknown tracks,
attempts to change the backing, and a full control queue report a rejected request.
Ctrl-C, `quit`, or closed input ends the session. This milestone auditions authored
parts; NPC engagement, progress changes, and Lua musical decisions are not yet
connected to playback.
