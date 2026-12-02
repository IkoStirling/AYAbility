#pragma once
#include <AYAbility/Ability.h>
#include <functional>
#include <map>

namespace ayt::ability {
/// Parameter identities understood by the optional reusable fire behavior.
namespace fire {
inline constexpr Id Amount=1, IntervalTicks=2, MinimumIntervalTicks=3, IntervalStepTicks=4;
inline constexpr Id StreakResetTicks=5, MagazineCapacity=6, ReloadTicks=7, Projectiles=8, SkillCooldownTicks=9;
inline constexpr Id Behavior=1;
}
namespace area {
inline constexpr Id Behavior=2, CooldownTicks=1;
}
namespace derived {
inline constexpr Id Behavior=3, CooldownTicks=1;
}

struct EquipmentState {
    Identity owner, identity;
    Id configuration=0;
    Value ammunition=0;
    std::uint32_t streak=0;
    std::uint64_t nextFireTick=0, lastFireTick=0, reloadUntil=0;
    bool reloading=false;
};
struct GrantedSkill { Id skill=0; std::uint32_t level=0; std::uint64_t nextReadyTick=0; };
struct FireEvent {
    std::uint64_t execution=0, tick=0, nextFireTick=0;
    Identity actor, equipment;
    Id activeSkill=0;
    Value amount=0, projectiles=1, ammunitionRemaining=0;
    std::uint32_t streak=0;
    ResolvedAction resolved;
};
struct FireRequest { Identity actor; std::uint64_t tick=0; Id activeSkill=0; };
struct ActivationRequest { Identity actor; std::uint64_t tick=0; Id activeSkill=0; };
struct ActivationEvent {
    std::uint64_t execution=0,tick=0;
    Identity actor;
    Id activeSkill=0;
    ResolvedAction resolved;
};

/// Owned runtime state for a coordinated gameplay checkpoint. No pointers or callbacks.
struct RuntimeCheckpoint {
    struct Actor {
        Identity identity,equipped;
        std::vector<GrantedSkill> skills;
    };
    std::uint32_t version=1;
    std::uint64_t nextExecution=1;
    std::vector<Actor> actors;
    std::vector<EquipmentState> equipment;
};

/// Single-owner headless runtime. The caller supplies the fixed Sim tick.
/// A pre-commit hook can atomically charge an external resource before local state changes.
class Runtime {
public:
    explicit Runtime(std::shared_ptr<const Catalog> catalog) : _catalog(std::move(catalog)) {}
    Result<void> addEquipment(Identity actor, Identity equipment, Id configuration);
    Result<void> equip(Identity actor, Identity equipment);
    /// Clear the selected equipment without deleting its owned runtime state.
    /// An already empty selection succeeds. Caller owns inventory transfer order.
    Result<void> unequip(Identity actor);
    /// Remove one owned equipment instance, also clearing selection if it is
    /// equipped. Rejects another actor's instance and preserves other grants.
    /// Released casts keep their existing snapshot/lifetime policy.
    Result<void> removeEquipment(Identity actor, Identity equipment);
    /// Atomically change one instance's owner within this Runtime, preserving
    /// ammunition, reload and cadence. If equipOnArrival is true, an occupied
    /// destination selection rejects without changing either actor.
    Result<void> transferEquipment(Identity from, Identity to, Identity equipment,
        bool equipOnArrival = false);
    Result<void> grant(Identity actor, Id skill, std::uint32_t level);
    Result<void> setLevel(Identity actor, Id skill, std::uint32_t level);
    Result<void> beginReload(Identity actor, std::uint64_t tick);
    /// A completed reload uses the equipment's capacity with persistent skill modifiers.
    Result<FireEvent> fire(FireRequest request,
        const std::function<Result<void>(const FireEvent&)>& preCommit={});
    /// Activate a non-equipment Area or Derived skill; the host installs its delivery after acceptance.
    Result<ActivationEvent> activate(ActivationRequest request,
        const std::function<Result<void>(const ActivationEvent&)>& preCommit={});
    Result<EquipmentState> equipment(Identity identity) const;
    Result<GrantedSkill> skill(Identity actor, Id skill) const;
    Result<std::optional<Identity>> equipped(Identity actor) const;
    Result<void> removeActor(Identity actor);
    /// Capture ammo, cadence, reload and skill cooldowns; immutable catalog is supplied separately.
    Result<RuntimeCheckpoint> checkpoint() const;
    /// Validate the complete snapshot against this catalog before replacing live state.
    Result<void> restoreCheckpoint(const RuntimeCheckpoint& checkpoint);
    /// Exchange complete runtime state without allocation at a quiescent Sim
    /// boundary. Returns false without mutation during a fire pre-commit hook.
    /// Useful for publishing a fully validated cross-module candidate.
    bool swapState(Runtime& other) noexcept;
private:
    struct ActorState {
        Identity equipped;
        std::map<Id,GrantedSkill> skills;
    };
    Result<Value> capacity(Id configuration, const ActorState& actor) const;
    Result<void> publishSkills(Identity actor, ActorState updated);
    std::shared_ptr<const Catalog> _catalog;
    std::map<Identity,ActorState> _actors;
    std::map<Identity,EquipmentState> _equipment;
    std::uint64_t _nextExecution=1;
    bool _committing=false;
};
} // namespace ayt::ability
