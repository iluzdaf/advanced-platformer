local HoverHeight = 40.0
local HoverSide = 16.0
local HoverArrival = 10.0
local DiveWeave = 0.5
local DiveWeaveSeconds = 0.2

local function targetOf(snapshot)
    return snapshot.targetCenter or snapshot.lastKnownTargetFeet
end

local function unit(vector)
    local length = vector:length()
    if length < 0.001 then
        return { x = 0, y = 0 }
    end
    return { x = vector.x / length, y = vector.y / length }
end

local function perchOf(memory, snapshot)
    return targetOf(snapshot) + vec2(memory.side * HoverSide, -HoverHeight)
end

return {
    facts = {
        perched = function(memory, snapshot)
            return memory.side ~= nil
                and snapshot.center:distance(perchOf(memory, snapshot)) <= HoverArrival
                and snapshot.facts.targetVisible
        end,

        belowTarget = function(_, snapshot)
            return snapshot.center.y > targetOf(snapshot).y + 4
        end,
    },

    activities = {
        hover = {
            description = "Fly to a perch HoverHeight above the target and HoverSide to one "
                .. "side, the side it came from after a climb, until perched.",
            enter = function(_, snapshot, memory)
                memory.side = memory.climbedSide
                    or (targetOf(snapshot).x < snapshot.center.x and 1 or -1)
                memory.climbedSide = nil
            end,
            update = function(_, snapshot, _, memory)
                return {
                    routeTo = perchOf(memory, snapshot) + vec2(0, 4),
                    aimAt = targetOf(snapshot),
                }
            end,
        },

        dive = {
            description = "Entered once perched: dive at the target, swinging DiveWeave to the "
                .. "left and right of its line every DiveWeaveSeconds, attacking, until below "
                .. "it or the dive time is up.",
            update = function(_, snapshot)
                local target = targetOf(snapshot)
                local toward = unit(target - snapshot.center)
                local swing = math.floor(snapshot.stateElapsed / DiveWeaveSeconds) % 2 == 0
                        and DiveWeave
                    or -DiveWeave
                return {
                    clearRoute = true,
                    direction = unit(
                        vec2(toward.x - toward.y * swing, toward.y + toward.x * swing)
                    ),
                    aimAt = target,
                    primaryAttackPressed = true,
                }
            end,
        },

        climb = {
            description = "Entered after a dive: climb away to the other side, attacking, then "
                .. "hover again.",
            enter = function(_, _, memory)
                memory.climbedSide = -(memory.side or 1)
            end,
            update = function(_, snapshot, _, memory)
                return {
                    clearRoute = true,
                    direction = unit(vec2(memory.climbedSide, -1.5)),
                    aimAt = targetOf(snapshot),
                    primaryAttackPressed = true,
                }
            end,
        },
    },
}
