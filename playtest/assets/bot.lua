local StillDistance = 0.5
local StillSecondsBeforeReplan = 1.0
local ArrivalDistance = 8.0
local LootShootDistance = 128.0
local LootChaseDistance = 160.0
local KiteDistance = 48.0
local KiteSecondsLimit = 1.0
local PotionItem = "Health potion"
local HoldSecondsLimit = 2.0
local NoHoldKind = "rat"
local ShooterKind = "zombie_soldier"
local FlyerKind = "bat"
local DodgeDistance = 96.0
local DodgeSecondsLimit = 1.5
local PouncerKind = "spider"
local PounceKeepAway = 128.0
local KeepAwaySecondsLimit = 2.0
local SpiderComingSeconds = 0.5
local SpiderComingStep = 0.1
local DoorReplansLimit = 4
local PushDistance = 48.0
local LowHealth = 2
local LateLevelSeconds = 150
local LevelChangeDistance = 64
local CellSize = 16
local NoProgressSeconds = 4.0
local UnstickSecondsLimit = 2.0
local UnstickJumpSeconds = 0.5
local PistolItem = "Pistol"
local ShotgunItem = "Shotgun"
local AmmoItem = "Ammo"
local SniperItem = "Sniper"
local ShotgunDistance = 64.0
local SniperDistance = 96.0
local BiteDistance = 24.0
local ArmSecondsLimit = 20.0

local function stillFor(memory, snapshot, step)
    local feet = snapshot.feet
    if memory.lastFeet ~= nil and feet:distance(memory.lastFeet) < StillDistance then
        memory.stillSeconds = (memory.stillSeconds or 0) + step
    else
        memory.stillSeconds = 0
    end
    memory.lastFeet = feet
    return memory.stillSeconds
end

local function routeWithReplan(memory, snapshot, step, destination)
    local short = snapshot.routeComplete and snapshot.feet:distance(destination) > ArrivalDistance
    if short or stillFor(memory, snapshot, step) >= StillSecondsBeforeReplan then
        memory.stillSeconds = 0
        return { clearRoute = true, routeTo = destination }
    end
    return { routeTo = destination }
end

local function withinBudget(spent, step, limit)
    return (spent or 0) + step <= limit
end

local function targetDistance(snapshot)
    local target = snapshot.targetCenter
    return target ~= nil and snapshot.center:distance(target) or nil
end

local function drinkWhenLow(snapshot, command)
    local health = snapshot.health
    if health ~= nil and health.current <= 1 and health.current < health.maximum then
        command.useItem = PotionItem
    end
    return command
end

local function attack(snapshot, command)
    local target = snapshot.targetCenter
    command.aimAt = target
    command.primaryAttackPressed = snapshot.facts.primaryReady
    command.secondaryAttackPressed = snapshot.facts.secondaryReady
        and snapshot.center:distance(target) <= BiteDistance
    return command
end

local function backAway(snapshot)
    local target = snapshot.targetCenter
    local away = target.x < snapshot.center.x and 1 or -1
    return attack(snapshot, {
        clearRoute = true,
        direction = { x = away, y = 0 },
        avoidLedges = true,
    })
end

local function fightNearest(snapshot, command)
    if snapshot.targetCenter ~= nil and snapshot.facts.targetVisible then
        command = attack(snapshot, command)
    end
    return command
end

local function alreadyCarriedGun(snapshot, item)
    return (item == PistolItem or item == ShotgunItem or item == SniperItem)
        and (snapshot.carried[item] or 0) > 0
end

local function freeLoot(memory, snapshot, command)
    local nearest, nearestDistance
    for _, pickup in ipairs(snapshot.pickups) do
        if pickup.breakableBelow ~= nil and not alreadyCarriedGun(snapshot, pickup.item) then
            local distance = snapshot.feet:distance(pickup.breakableBelow)
            if
                distance <= LootShootDistance
                and (nearestDistance == nil or distance < nearestDistance)
            then
                nearest, nearestDistance = pickup, distance
            end
        end
    end
    if nearest ~= nil then
        command.aimAt = nearest.breakableBelow
        command.primaryAttackPressed = snapshot.facts.primaryReady
        memory.freedItem = nearest.item
    end
    return command
end

local function onTheWay(memory, snapshot, command)
    command = freeLoot(memory, snapshot, command)
    command = drinkWhenLow(snapshot, command)
    return fightNearest(snapshot, command)
end

local function loaded(snapshot, gun)
    return (snapshot.carried[gun] or 0) > 0 and (snapshot.carried[AmmoItem] or 0) > 0
end

local function firstLoaded(snapshot)
    for _, gun in ipairs({ PistolItem, ShotgunItem, SniperItem }) do
        if loaded(snapshot, gun) then
            return gun
        end
    end
    return nil
end

local function weaponFor(snapshot)
    local distance = targetDistance(snapshot)
    if not snapshot.facts.targetVisible or distance == nil then
        return snapshot.equipped or firstLoaded(snapshot)
    end
    if distance <= ShotgunDistance and loaded(snapshot, ShotgunItem) then
        return ShotgunItem
    end
    if distance >= SniperDistance and loaded(snapshot, SniperItem) then
        return SniperItem
    end
    return firstLoaded(snapshot)
end

local function stillPlaced(snapshot, item, feet, skipped)
    if feet == nil or (skipped or {})[tostring(feet)] then
        return false
    end
    for _, pickup in ipairs(snapshot.pickups) do
        if pickup.item == item and pickup.feet == feet then
            return true
        end
    end
    return false
end

local function nearestPickupOf(snapshot, item, skipped)
    local nearest, nearestDistance
    for _, pickup in ipairs(snapshot.pickups) do
        if pickup.item == item and not (skipped or {})[tostring(pickup.feet)] then
            local distance = snapshot.feet:distance(pickup.feet)
            if nearestDistance == nil or distance < nearestDistance then
                nearest, nearestDistance = pickup.feet, distance
            end
        end
    end
    return nearest
end

local function wantedGun(memory, snapshot)
    local skipped = memory.skippedGuns or {}
    local carriesGun = false
    for _, gun in ipairs({ PistolItem, ShotgunItem, SniperItem }) do
        carriesGun = carriesGun or (snapshot.carried[gun] or 0) > 0
    end
    local nearest, nearestDistance
    for _, pickup in ipairs(snapshot.pickups) do
        local item = pickup.item
        local gun = item == PistolItem or item == ShotgunItem or item == SniperItem
        local wanted = gun or (item == AmmoItem and carriesGun)
        if wanted and pickup.breakableBelow == nil and not skipped[tostring(pickup.feet)] then
            local distance = snapshot.feet:distance(pickup.feet)
            if nearestDistance == nil or distance < nearestDistance then
                nearest, nearestDistance = pickup.feet, distance
            end
        end
    end
    return nearest
end

local function newGun(memory, snapshot)
    local skipped = memory.skippedGuns or {}
    local nearest, nearestDistance
    for _, pickup in ipairs(snapshot.pickups) do
        local item = pickup.item
        local gun = item == PistolItem or item == ShotgunItem or item == SniperItem
        if
            gun
            and (snapshot.carried[item] or 0) == 0
            and pickup.breakableBelow == nil
            and not skipped[tostring(pickup.feet)]
        then
            local distance = snapshot.feet:distance(pickup.feet)
            if nearestDistance == nil or distance < nearestDistance then
                nearest, nearestDistance = pickup.feet, distance
            end
        end
    end
    return nearest
end

local function gunToFetch(memory, snapshot)
    if firstLoaded(snapshot) == nil then
        return wantedGun(memory, snapshot)
    end
    return newGun(memory, snapshot)
end

local function stillWanted(memory, snapshot, feet)
    if feet == nil or (memory.skippedGuns or {})[tostring(feet)] then
        return false
    end
    for _, pickup in ipairs(snapshot.pickups) do
        if pickup.feet == feet then
            return true
        end
    end
    return false
end

local function nearestOf(feet, points)
    local nearest, nearestDistance
    for _, point in ipairs(points) do
        local distance = feet:distance(point)
        if nearestDistance == nil or distance < nearestDistance then
            nearest, nearestDistance = point, distance
        end
    end
    return nearest
end

local function stillListed(point, points)
    for _, listed in ipairs(points) do
        if listed == point then
            return true
        end
    end
    return false
end

local function chooseDoor(memory, snapshot)
    local doors = snapshot.unexploredDoors
    local skipped = memory.skippedDoors or {}
    memory.skippedDoors = skipped
    local door = memory.door
    if door ~= nil and stillListed(door, doors) and not skipped[tostring(door)] then
        return door
    end
    local open = {}
    for _, listed in ipairs(doors) do
        if not skipped[tostring(listed)] then
            open[#open + 1] = listed
        end
    end
    if #open == 0 then
        memory.skippedDoors = {}
        open = doors
    end
    memory.door = nearestOf(snapshot.feet, open)
    return memory.door
end

local function aimAtDoor(memory, door)
    memory.routedDoor = door
    memory.doorGoal = door
    memory.doorTries = 0
    memory.doorReplans = 0
end

local function pushedPast(snapshot, door, tries)
    local away = door - snapshot.feet
    local length = away:length()
    local pushes = {
        length > 0 and away * (PushDistance / length) or vec2(0, 0),
        vec2(0, -PushDistance),
        vec2(-PushDistance, 0),
        vec2(PushDistance, 0),
        vec2(0, PushDistance),
    }
    local push = pushes[tries]
    return push ~= nil and door + push or nil
end

local function gaveUpOnGoal(memory, snapshot)
    local goal = memory.doorGoal
    local endedShort = snapshot.routeStatus == "unreachable"
        and snapshot.routeComplete
        and snapshot.feet:distance(goal) > ArrivalDistance
    return endedShort or memory.doorReplans >= DoorReplansLimit
end

return {
    facts = {
        exitKnown = function(_, snapshot)
            return snapshot.exitFeet ~= nil
        end,

        targetClosingIn = function(memory, snapshot, step)
            local facts = snapshot.facts
            local distance = targetDistance(snapshot)
            local closing = distance ~= nil
                and memory.lastTargetDistance ~= nil
                and distance < memory.lastTargetDistance
            memory.lastTargetDistance = distance
            local target = snapshot.targetCenter
            local towardsBot = target ~= nil
                and memory.lastTargetCenter ~= nil
                and target:distance(snapshot.center)
                    < memory.lastTargetCenter:distance(snapshot.center)
            memory.lastTargetCenter = target
            if
                not (
                    facts.targetVisible
                    and facts.targetOnSameSurface
                    and closing
                    and towardsBot
                    and distance <= KiteDistance
                )
            then
                memory.kiteSeconds = 0
                return false
            end
            return withinBudget(memory.kiteSeconds, step, KiteSecondsLimit)
        end,

        nonRatInRange = function(memory, snapshot, step)
            local facts = snapshot.facts
            if
                not (
                    facts.targetVisible
                    and facts.targetOnSameSurface
                    and facts.targetInPrimaryRange
                    and snapshot.targetKind ~= nil
                    and snapshot.targetKind ~= NoHoldKind
                    and snapshot.targetKind ~= ShooterKind
                )
            then
                memory.holdSeconds = 0
                return false
            end
            return withinBudget(memory.holdSeconds, step, HoldSecondsLimit)
        end,

        batDiving = function(memory, snapshot, step)
            local distance = targetDistance(snapshot)
            local closing = distance ~= nil
                and memory.lastDiveDistance ~= nil
                and distance < memory.lastDiveDistance
            memory.lastDiveDistance = distance
            if
                not (
                    snapshot.facts.targetVisible
                    and snapshot.targetKind == FlyerKind
                    and closing
                    and distance <= DodgeDistance
                    and firstLoaded(snapshot) ~= nil
                )
            then
                memory.dodgeSeconds = 0
                return false
            end
            return withinBudget(memory.dodgeSeconds, step, DodgeSecondsLimit)
        end,

        spiderNear = function(memory, snapshot, step)
            local center = snapshot.targetKind == PouncerKind and snapshot.targetCenter or nil
            local last = memory.lastSpiderCenter
            memory.lastSpiderCenter = center
            memory.sinceSpiderCame = (memory.sinceSpiderCame or SpiderComingSeconds) + step
            if
                center ~= nil
                and last ~= nil
                and center:distance(last) < CellSize
                and last:distance(snapshot.center) - center:distance(snapshot.center)
                    > SpiderComingStep
            then
                memory.sinceSpiderCame = 0
            end
            local distance = targetDistance(snapshot)
            if
                not (
                    snapshot.facts.targetVisible
                    and snapshot.targetKind == PouncerKind
                    and distance ~= nil
                    and distance <= PounceKeepAway
                    and firstLoaded(snapshot) ~= nil
                    and memory.sinceSpiderCame < SpiderComingSeconds
                )
            then
                memory.keepAwaySeconds = 0
                return false
            end
            return withinBudget(memory.keepAwaySeconds, step, KeepAwaySecondsLimit)
        end,

        potionNeeded = function(memory, snapshot, step)
            local feet = snapshot.feet
            local jumped = memory.levelClockFeet ~= nil
                and feet:distance(memory.levelClockFeet) > LevelChangeDistance
            if jumped or (snapshot.exitFeet == nil and memory.exitWasKnown) then
                memory.levelSeconds = 0
            end
            memory.levelClockFeet = feet
            memory.exitWasKnown = snapshot.exitFeet ~= nil
            memory.levelSeconds = (memory.levelSeconds or 0) + step
            local health = snapshot.health
            if health == nil or health.current > LowHealth then
                return false
            end
            local late = memory.levelSeconds > LateLevelSeconds
            if late and snapshot.exitFeet ~= nil and health.current > 1 then
                return false
            end
            memory.unreachablePotions = memory.unreachablePotions or {}
            return nearestPickupOf(snapshot, PotionItem, memory.unreachablePotions) ~= nil
        end,

        gunWanted = function(memory, snapshot)
            return gunToFetch(memory, snapshot) ~= nil
        end,

        weaponBetter = function(_, snapshot)
            return weaponFor(snapshot) ~= snapshot.equipped
        end,

        noProgress = function(memory, snapshot, step)
            local level = tostring(snapshot.exitFeet)
            if memory.progressLevel ~= level then
                memory.progressLevel = level
                memory.seenCells = {}
                memory.noProgressSeconds = 0
            end
            local feet = snapshot.feet
            local cell = math.floor(feet.x / CellSize) .. "," .. math.floor(feet.y / CellSize)
            if memory.seenCells[cell] then
                memory.noProgressSeconds = memory.noProgressSeconds + step
            else
                memory.seenCells[cell] = true
                memory.noProgressSeconds = 0
            end
            if memory.noProgressSeconds < NoProgressSeconds then
                memory.unstickSeconds = 0
                return false
            end
            if withinBudget(memory.unstickSeconds, step, UnstickSecondsLimit) then
                return true
            end
            memory.noProgressSeconds = 0
            memory.unstickSeconds = 0
            return false
        end,

        freedLootNearby = function(memory, snapshot)
            if memory.freedItem == nil then
                return false
            end
            for _, pickup in ipairs(snapshot.pickups) do
                if
                    pickup.item == memory.freedItem
                    and not alreadyCarriedGun(snapshot, pickup.item)
                    and pickup.breakableBelow == nil
                    and snapshot.feet:distance(pickup.feet) <= LootChaseDistance
                then
                    return true
                end
            end
            memory.freedItem = nil
            return false
        end,
    },

    activities = {
        explore = {
            description = "Entered while exitKnown is false: route to the nearest door into a "
                .. "room the bot has not entered, keeping that door while it stays "
                .. "unexplored and asking for a fresh route as travel does. When the "
                .. "route ends short as unreachable or has needed DoorReplansLimit "
                .. "fresh routes, aim PushDistance past the door, away from the bot, "
                .. "then skip the door if that fails too, until every door is "
                .. "skipped. Stand still when no door is left, and do the same on "
                .. "the way as travel.",
            update = function(_, snapshot, step, memory)
                local door = chooseDoor(memory, snapshot)
                if door ~= memory.routedDoor then
                    aimAtDoor(memory, door)
                elseif door ~= nil and gaveUpOnGoal(memory, snapshot) then
                    memory.doorTries = memory.doorTries + 1
                    memory.doorReplans = 0
                    memory.doorGoal = pushedPast(snapshot, door, memory.doorTries)
                    if memory.doorGoal == nil then
                        memory.skippedDoors[tostring(door)] = true
                        door = chooseDoor(memory, snapshot)
                        aimAtDoor(memory, door)
                    end
                end
                if door == nil then
                    return onTheWay(memory, snapshot, { clearRoute = true })
                end
                local command = routeWithReplan(memory, snapshot, step, memory.doorGoal)
                if command.clearRoute then
                    memory.doorReplans = memory.doorReplans + 1
                end
                return onTheWay(memory, snapshot, command)
            end,
        },

        travel = {
            description = "Entered while exitKnown: route to the level exit, asking for a fresh "
                .. "route when the route ends short of it or the bot has stood still "
                .. "for a second; on the way, shoot the breakable tile under the "
                .. "nearest pickup within LootShootDistance, shoot the opponent in "
                .. "sight and drink a potion at 1 health.",
            update = function(_, snapshot, step, memory)
                local exit = snapshot.exitFeet
                local command = exit == nil and { clearRoute = true }
                    or routeWithReplan(memory, snapshot, step, exit)
                return onTheWay(memory, snapshot, command)
            end,
        },

        loot = {
            description = "Entered while freedLootNearby: route to the pickup the bot shot "
                .. "free, unless it is a gun already in the bag, while it stays within "
                .. "LootChaseDistance, doing the same on the way as travel.",
            update = function(_, snapshot, step, memory)
                local pickup = nearestPickupOf(snapshot, memory.freedItem)
                local command = routeWithReplan(memory, snapshot, step, pickup)
                return onTheWay(memory, snapshot, command)
            end,
        },

        heal = {
            description = "Entered while potionNeeded: at LowHealth health, route to the "
                .. "nearest health potion in the level the route has not found "
                .. "unreachable, keeping that potion as the goal while it is still "
                .. "there, doing the same on the way as travel; the potion is drunk "
                .. "from the bag once health is down to 1. Once the exit is known and the "
                .. "level has run LateLevelSeconds, only 1 health enters it.",
            update = function(_, snapshot, step, memory)
                local potion = memory.healTarget
                if not stillPlaced(snapshot, PotionItem, potion, memory.unreachablePotions) then
                    potion = nearestPickupOf(snapshot, PotionItem, memory.unreachablePotions)
                end
                if snapshot.routeStatus == "unreachable" and memory.healTarget == potion then
                    memory.unreachablePotions[tostring(potion)] = true
                end
                memory.healTarget = potion
                local command = routeWithReplan(memory, snapshot, step, potion)
                return onTheWay(memory, snapshot, command)
            end,
        },

        arm = {
            description = "Entered while gunWanted: with no loaded gun, route to the nearest "
                .. "gun, carried or not since a carried gun's pickup gives its ammo, or "
                .. "ammo when it carries a gun; with a loaded gun, route to the nearest gun "
                .. "it does not carry yet; either in a room it has entered, keeping that "
                .. "pickup as the goal while it is still there, doing the same "
                .. "on the way as travel. A pickup the "
                .. "route finds unreachable, or not taken within ArmSecondsLimit, is "
                .. "skipped for the rest of the level.",
            update = function(_, snapshot, step, memory)
                local level = tostring(snapshot.exitFeet)
                if memory.armLevel ~= level or memory.skippedGuns == nil then
                    memory.armLevel = level
                    memory.skippedGuns = {}
                end
                local gun = gunToFetch(memory, snapshot)
                if gun ~= nil and stillWanted(memory, snapshot, memory.armTarget) then
                    gun = memory.armTarget
                end
                if gun == nil then
                    return onTheWay(memory, snapshot, { clearRoute = true })
                end
                if gun ~= memory.armTarget then
                    memory.armTarget = gun
                    memory.armSeconds = 0
                    return onTheWay(memory, snapshot, { clearRoute = true, routeTo = gun })
                end
                memory.armSeconds = memory.armSeconds + step
                local late = memory.armSeconds > ArmSecondsLimit
                if snapshot.routeStatus == "unreachable" or late then
                    memory.skippedGuns[tostring(gun)] = true
                end
                local command = routeWithReplan(memory, snapshot, step, gun)
                return onTheWay(memory, snapshot, command)
            end,
        },

        unstick = {
            description = "Entered while noProgress: the bot has reached no new cell for "
                .. "NoProgressSeconds. Give up the potion heal was heading for, if "
                .. "any, and walk the other way from last time, jumping every "
                .. "UnstickJumpSeconds, for at most UnstickSecondsLimit, then try "
                .. "the goal again.",
            enter = function(_, snapshot, memory)
                local health = snapshot.health
                if
                    memory.healTarget ~= nil
                    and memory.unreachablePotions ~= nil
                    and health ~= nil
                    and health.current <= LowHealth
                then
                    memory.unreachablePotions[tostring(memory.healTarget)] = true
                end
                memory.unstickDirection = -(memory.unstickDirection or -1)
            end,
            update = function(_, snapshot, step, memory)
                memory.unstickSeconds = (memory.unstickSeconds or 0) + step
                local jump = memory.unstickSeconds % UnstickJumpSeconds < step
                return onTheWay(memory, snapshot, {
                    clearRoute = true,
                    direction = { x = memory.unstickDirection, y = 0 },
                    jumpPressed = jump,
                    jumpHeld = true,
                })
            end,
        },

        switchWeapon = {
            description = "Entered while weaponBetter: equip the shotgun for an opponent in "
                .. "sight within ShotgunDistance, the sniper for one at SniperDistance or "
                .. "further, when the bag holds that gun and ammo, and otherwise the "
                .. "pistol, then the shotgun, then the sniper, whichever is loaded; with no "
                .. "opponent in sight keep the equipped gun or draw the first loaded one; "
                .. "keep attacking the opponent in sight.",
            update = function(_, snapshot)
                local command = fightNearest(snapshot, { clearRoute = true })
                command.useItem = weaponFor(snapshot) or snapshot.equipped
                return command
            end,
        },

        kite = {
            description = "Entered while targetClosingIn: back away from an opponent in sight"
                .. " on the same surface that is within KiteDistance and moving closer, "
                .. "aiming and firing at it, for at most KiteSecondsLimit per "
                .. "approach.",
            update = function(_, snapshot, step, memory)
                memory.kiteSeconds = (memory.kiteSeconds or 0) + step
                return drinkWhenLow(snapshot, backAway(snapshot))
            end,
        },

        hold = {
            description = "Entered while nonRatInRange: stand and shoot at an opponent in "
                .. "sight that is not a rat or zombie soldier while it is in primary "
                .. "range on the same surface, for at most HoldSecondsLimit per opponent.",
            update = function(_, snapshot, step, memory)
                memory.holdSeconds = (memory.holdSeconds or 0) + step
                return drinkWhenLow(snapshot, attack(snapshot, { clearRoute = true }))
            end,
        },

        dodge = {
            description = "Entered while batDiving: while carrying a loaded gun, run from a "
                .. "bat in sight that is within DodgeDistance and closing in, dropping off "
                .. "ledges if they are in the way, aiming and firing at it, for at most "
                .. "DodgeSecondsLimit per dive. With only the bite it is not entered, so the "
                .. "bot keeps going and bites the bat once it is in reach.",
            update = function(_, snapshot, step, memory)
                memory.dodgeSeconds = (memory.dodgeSeconds or 0) + step
                local command = backAway(snapshot)
                command.avoidLedges = false
                return drinkWhenLow(snapshot, command)
            end,
        },

        keepAway = {
            description = "Entered while spiderNear: while carrying a loaded gun, back away "
                .. "from a spider in sight within PounceKeepAway that came closer in the last "
                .. "SpiderComingSeconds, aiming and firing at it, for at most "
                .. "KeepAwaySecondsLimit per approach. With only the bite, or while the spider "
                .. "stays put, it is not entered, so the bot walks on past the spider.",
            update = function(_, snapshot, step, memory)
                memory.keepAwaySeconds = (memory.keepAwaySeconds or 0) + step
                return drinkWhenLow(snapshot, backAway(snapshot))
            end,
        },
    },
}
