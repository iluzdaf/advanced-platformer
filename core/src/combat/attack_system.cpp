#include "advanced_platformer/combat/attack_system.hpp"

#include <algorithm>
#include <optional>
#include <cmath>
#include <vector>
#include <variant>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_attacks.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/combat/attack.hpp"
#include "advanced_platformer/inventory/item.hpp"
#include "advanced_platformer/inventory/item_id.hpp"
#include "advanced_platformer/inventory/item_use.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/movement/pounce.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/world/world_requests.hpp"

namespace advanced_platformer
{
    namespace
    {
        bool hasHit(const std::vector<ActorId>& hits, ActorId id)
        {
            return std::ranges::find(hits, id) != hits.end();
        }

        Projectile makeProjectile(
            const Actor& actor,
            const RangedWeapon& weapon,
            std::optional<ItemId> item,
            glm::vec2 direction)
        {
            const glm::vec2 actorCenter = centerOf(actor.body.bounds);
            const float actorRadius =
                std::max(actor.body.bounds.size.x, actor.body.bounds.size.y) * 0.5F;
            const float projectileRadius =
                std::max(weapon.projectileSize.x, weapon.projectileSize.y) * 0.5F;
            const glm::vec2 projectileCenter =
                actorCenter + direction * (actorRadius + projectileRadius);

            Projectile projectile;
            projectile.bounds = boxCenteredOn(projectileCenter, weapon.projectileSize);
            projectile.velocity = direction * weapon.projectileSpeed;
            projectile.damage = weapon.damage;
            projectile.lifetimeRemaining = weapon.projectileLifetime;
            projectile.owner = actor.id;
            projectile.weapon = item;
            projectile.team = actor.team;
            projectile.sprite = weapon.projectileSprite;
            projectile.breaksTiles = weapon.breaksTiles;
            projectile.pierces = weapon.pierces;
            return projectile;
        }

        glm::vec2 rotated(glm::vec2 direction, float radians)
        {
            const float cosine = std::cos(radians);
            const float sine = std::sin(radians);
            return {
                direction.x * cosine - direction.y * sine,
                direction.x * sine + direction.y * cosine};
        }

        void beginShot(
            const Actor& actor,
            RangedWeapon& weapon,
            std::optional<ItemId> item,
            WorldRequests& requests,
            World& world)
        {
            weapon.phase = RangedPhase::Shoot;
            weapon.phaseTimeRemaining = weapon.shootDuration;
            weapon.lastFiredTimeSeconds = world.simulationTimeSeconds();
            world.recordEvent({actor.id, feetOf(actor.body.bounds), WorldEventKind::Shot});
            const glm::vec2 aim = glm::normalize(actor.intentions.aimDirection);
            const float spread = glm::radians(weapon.spreadDegrees);
            for (int pellet = 0; pellet < weapon.projectilesPerShot; ++pellet)
            {
                const float angle =
                    weapon.projectilesPerShot == 1
                        ? 0.0F
                        : spread * (static_cast<float>(pellet) /
                                        static_cast<float>(weapon.projectilesPerShot - 1) -
                                    0.5F);
                requests.spawnProjectile(makeProjectile(actor, weapon, item, rotated(aim, angle)));
            }
        }

        void enterNextPhase(RangedWeapon& weapon)
        {
            switch (weapon.phase)
            {
            case RangedPhase::Ready:
                return;
            case RangedPhase::Shoot:
                weapon.phase = RangedPhase::Recovery;
                weapon.phaseTimeRemaining = weapon.recoveryDuration;
                return;
            case RangedPhase::Recovery:
                weapon.phase = RangedPhase::Ready;
                weapon.phaseTimeRemaining = 0.0F;
                return;
            }
        }

        void advanceShot(RangedWeapon& weapon, float deltaTime)
        {
            float remaining = deltaTime;
            while (weapon.phase != RangedPhase::Ready && remaining >= weapon.phaseTimeRemaining)
            {
                remaining -= weapon.phaseTimeRemaining;
                enterNextPhase(weapon);
            }

            if (weapon.phase != RangedPhase::Ready)
            {
                weapon.phaseTimeRemaining -= remaining;
            }
        }

        bool hasAimDirection(const Actor& actor)
        {
            if (!isFinite(actor.intentions.aimDirection))
            {
                return false;
            }
            const float lengthSquared =
                glm::dot(actor.intentions.aimDirection, actor.intentions.aimDirection);
            return std::isfinite(lengthSquared) && lengthSquared > 0.0F;
        }

        void beginBite(BiteAttack& bite)
        {
            bite.phase = BitePhase::Windup;
            bite.phaseTimeRemaining = bite.windupDuration;
            bite.actorsHit.clear();
        }

        void enterNextPhase(BiteAttack& bite)
        {
            switch (bite.phase)
            {
            case BitePhase::Ready:
                return;
            case BitePhase::Windup:
                bite.phase = BitePhase::Active;
                bite.phaseTimeRemaining = bite.activeDuration;
                return;
            case BitePhase::Active:
                bite.phase = BitePhase::Recovery;
                bite.phaseTimeRemaining = bite.recoveryDuration;
                return;
            case BitePhase::Recovery:
                bite.phase = BitePhase::Ready;
                bite.phaseTimeRemaining = 0.0F;
                return;
            }
        }

        bool advanceBite(BiteAttack& bite, float deltaTime)
        {
            bool activeDuringUpdate = bite.phase == BitePhase::Active;
            float remaining = deltaTime;
            while (bite.phase != BitePhase::Ready && remaining >= bite.phaseTimeRemaining)
            {
                remaining -= bite.phaseTimeRemaining;
                enterNextPhase(bite);
                activeDuringUpdate = activeDuringUpdate || bite.phase == BitePhase::Active;
            }

            if (bite.phase != BitePhase::Ready)
            {
                bite.phaseTimeRemaining -= remaining;
            }
            return activeDuringUpdate;
        }

        std::optional<glm::vec2> knockbackFrom(
            const Actor& actor,
            const std::optional<Knockback>& knockback,
            const Actor& target)
        {
            if (!knockback.has_value())
            {
                return std::nullopt;
            }
            const float offset = centerOf(target.body.bounds).x - centerOf(actor.body.bounds).x;
            float direction = actor.facing == Facing::Left ? -1.0F : 1.0F;
            if (offset != 0.0F)
            {
                direction = offset < 0.0F ? -1.0F : 1.0F;
            }
            return glm::vec2{direction * knockback->speed, -knockback->lift};
        }

        void updateContactDamage(
            Actor& actor,
            ContactDamage& contact,
            bool held,
            const World& world,
            WorldRequests& requests)
        {
            const bool requested = actor.life == LifeState::Alive && held;
            if (!requested || !contact.active)
            {
                contact.actorsHit.clear();
            }
            contact.active = requested;
            if (contact.active)
            {
                for (const Actor& target : world.actors())
                {
                    if (target.id == actor.id || target.life != LifeState::Alive ||
                        !target.health.has_value() || !areOpponents(actor.team, target.team) ||
                        std::ranges::find(contact.actorsHit, target.id) !=
                            contact.actorsHit.end() ||
                        !overlaps(actor.body.bounds, target.body.bounds))
                    {
                        continue;
                    }
                    requests.damage(
                        target.id,
                        contact.damage,
                        knockbackFrom(actor, contact.knockback, target),
                        actor.id);
                    contact.actorsHit.push_back(target.id);
                }
            }
        }

        void updateRangedAttack(
            Actor& actor,
            RangedWeapon& weapon,
            bool pressed,
            std::optional<ItemId> item,
            std::optional<ItemId> ammo,
            World& world,
            WorldRequests& requests,
            float deltaTime)
        {
            if (actor.life != LifeState::Alive)
            {
                weapon.phase = RangedPhase::Ready;
                weapon.phaseTimeRemaining = 0.0F;
            }
            else if (weapon.phase == RangedPhase::Ready && pressed && hasAimDirection(actor))
            {
                beginShot(actor, weapon, item, requests, world);
                if (ammo.has_value() && actor.inventory.has_value())
                {
                    actor.inventory->remove(*ammo, 1);
                }
            }
            else
            {
                advanceShot(weapon, deltaTime);
            }
        }

        void updateBiteAttack(
            Actor& actor,
            BiteAttack& bite,
            bool pressed,
            const World& world,
            WorldRequests& requests,
            float deltaTime)
        {
            if (actor.life != LifeState::Alive)
            {
                bite.phase = BitePhase::Ready;
                bite.phaseTimeRemaining = 0.0F;
                bite.actorsHit.clear();
                return;
            }

            bool activeDuringUpdate = false;
            if (bite.phase == BitePhase::Ready && pressed)
            {
                beginBite(bite);
            }
            else
            {
                activeDuringUpdate = advanceBite(bite, deltaTime);
            }

            if (!activeDuringUpdate)
            {
                return;
            }

            const Aabb hitbox = biteHitbox(actor.body.bounds, bite, actor.facing);
            for (const Actor& target : world.actors())
            {
                if (target.id == actor.id || target.life != LifeState::Alive ||
                    !target.health.has_value() || !areOpponents(actor.team, target.team) ||
                    hasHit(bite.actorsHit, target.id) || !overlaps(hitbox, target.body.bounds))
                {
                    continue;
                }

                requests.damage(target.id, bite.damage, std::nullopt, actor.id);
                bite.actorsHit.push_back(target.id);
            }
        }
    }

    Aabb biteHitbox(const Aabb& actorBounds, const BiteAttack& bite, Facing facing)
    {
        const float left = facing == Facing::Right
                               ? rightOf(actorBounds) + bite.reach
                               : actorBounds.topLeft.x - bite.reach - bite.hitboxSize.x;
        return {{left, centerOf(actorBounds).y - bite.hitboxSize.y * 0.5F}, bite.hitboxSize};
    }

    namespace
    {
        void updatePounceDamage(
            const Actor& actor,
            Pounce& pounce,
            const World& world,
            WorldRequests& requests)
        {
            if (actor.life != LifeState::Alive)
            {
                pounce.actorsHit.clear();
                return;
            }
            if (pounce.phase != PouncePhase::Airborne)
            {
                return;
            }
            for (const Actor& target : world.actors())
            {
                if (target.id == actor.id || target.life != LifeState::Alive ||
                    !target.health.has_value() || !areOpponents(actor.team, target.team) ||
                    hasHit(pounce.actorsHit, target.id) ||
                    !overlaps(actor.body.bounds, target.body.bounds))
                {
                    continue;
                }
                requests.damage(
                    target.id,
                    pounce.config.damage,
                    knockbackFrom(actor, pounce.config.knockback, target),
                    actor.id);
                pounce.actorsHit.push_back(target.id);
            }
        }

        std::optional<ItemId> ammoSpentBy(const World& world, const Actor& actor, AttackSlot slot)
        {
            if (slot != AttackSlot::Primary || !actor.equippedWeapon.has_value())
            {
                return std::nullopt;
            }
            return world.itemDefinition(*actor.equippedWeapon).ammo;
        }
    }

    void updateAttacks(World& world, WorldRequests& requests, float deltaTime)
    {
        requireSeconds(deltaTime, "Attacks time step");

        for (Actor& actor : world.actors())
        {
            if (actor.equippedWeapon.has_value() && !hasAmmo(world, actor))
            {
                holsterWeapon(actor);
            }
            for (const AttackSlot slot : AttackSlots)
            {
                std::optional<Attack>& attack = attackIn(actor, slot);
                if (!attack.has_value())
                {
                    continue;
                }
                const bool pressed =
                    attackPressed(actor.intentions, slot) ||
                    (slot == AttackSlot::Secondary && !actor.primaryAttack.has_value() &&
                     actor.intentions.primaryAttackPressed);
                if (auto* bite = std::get_if<BiteAttack>(&*attack))
                {
                    updateBiteAttack(actor, *bite, pressed, world, requests, deltaTime);
                }
                else if (auto* weapon = std::get_if<RangedWeapon>(&*attack))
                {
                    updateRangedAttack(
                        actor,
                        *weapon,
                        pressed,
                        slot == AttackSlot::Primary ? actor.equippedWeapon : std::nullopt,
                        ammoSpentBy(world, actor, slot),
                        world,
                        requests,
                        deltaTime);
                }
                else if (auto* contact = std::get_if<ContactDamage>(&*attack))
                {
                    updateContactDamage(actor, *contact, pressed, world, requests);
                }
                else if (auto* pounce = std::get_if<Pounce>(&*attack))
                {
                    updatePounceDamage(actor, *pounce, world, requests);
                }
            }
        }
    }
}
