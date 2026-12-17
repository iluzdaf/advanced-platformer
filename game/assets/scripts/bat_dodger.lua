local WeaveSeconds = 0.4
local ClimbRise = 1.5
local DodgeMargin = 10
local DodgeSeconds = 0.25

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

local function shotSide(snapshot)
    for _, shot in ipairs(snapshot.shots) do
        local speed = shot.velocity:length()
        if speed > 0.001 then
            local heading = shot.velocity / speed
            local toBat = snapshot.center - shot.center
            local side = vec2(-heading.y, heading.x)
            local offset = toBat:dot(side)
            if toBat:dot(heading) > 0 and math.abs(offset) < DodgeMargin then
                return offset > 0 and side or side * -1
            end
        end
    end
    return nil
end

local function dodge(snapshot, step, memory)
    if not memory.dodgeLeft or memory.dodgeLeft <= 0 then
        local side = shotSide(snapshot)
        if not side then
            return nil
        end
        memory.dodgeSide = side
        memory.dodgeLeft = DodgeSeconds
    end
    memory.dodgeLeft = memory.dodgeLeft - step
    return { clearRoute = true, direction = memory.dodgeSide, aimAt = targetOf(snapshot) }
end

return {
    activities = {
        wait = {
            description = "Hover in place; while the target is known, weave left and right at "
                .. "full speed and aim at it. A shot it sees coming sends it a body's width and "
                .. "more out of the shot's path.",
            update = function(self, snapshot, step, memory)
                local dodging = dodge(snapshot, step, memory)
                if dodging then
                    return dodging
                end
                if not snapshot.facts.targetKnown then
                    return { clearRoute = true }
                end
                local side = math.floor(snapshot.stateElapsed / WeaveSeconds) % 2 == 0 and 1 or -1
                return {
                    clearRoute = true,
                    direction = { x = side, y = 0 },
                    aimAt = targetOf(snapshot),
                }
            end,
        },
        dive = {
            description = "Fly straight at the target, biting, unless it is dodging a shot.",
            update = function(self, snapshot, step, memory)
                local dodging = dodge(snapshot, step, memory)
                if dodging then
                    return dodging
                end
                local target = targetOf(snapshot)
                return {
                    clearRoute = true,
                    direction = unit(target - snapshot.center),
                    aimAt = target,
                    primaryAttackPressed = true,
                }
            end,
        },
        climb = {
            description = "Fly up and away from the side the target was on when the dive ended, "
                .. "unless it is dodging a shot.",
            enter = function(self, snapshot)
                self.side = targetOf(snapshot).x < snapshot.center.x and 1 or -1
            end,
            update = function(self, snapshot, step, memory)
                local dodging = dodge(snapshot, step, memory)
                if dodging then
                    return dodging
                end
                return {
                    clearRoute = true,
                    direction = unit(vec2(self.side, -ClimbRise)),
                    aimAt = targetOf(snapshot),
                }
            end,
        },
    },
}
