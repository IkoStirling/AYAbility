#include <AYTest.h>
#include <AYAbility/Derived.h>
#include <AYAbility/Authoring.h>
#include "Fixtures.h"
#include <stdexcept>

TEST_SUITE(AbilityRuntimeTests)
TEST_CASE(passive_capacity_change_preserves_checkpoint_and_reload_time) {
    auto base = fixture::catalog();
    auto skill = *base->findSkill(201);
    skill.parameters = {fixture::replace(fire::MagazineCapacity, 2)};
    auto cat = Catalog::compile({*base->findAction(10)}, {*base->findEquipment(101)}, {skill}).value();
    Runtime runtime(cat);
    CHECK(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK(runtime.grant(fixture::actor,201,1).has_value());
    CHECK(runtime.equipment(fixture::pistol)->ammunition == 2);
    Runtime restored(cat);
    CHECK(restored.restoreCheckpoint(*runtime.checkpoint()).has_value());
    CHECK(restored.fire({fixture::actor,100}).has_value());
    CHECK(!restored.beginReload(fixture::actor,1));
    CHECK(restored.beginReload(fixture::actor,100).has_value());
}

TEST_CASE(active_shot_completes_reload_using_persistent_capacity) {
    const auto base = fixture::catalog();
    auto active = *base->findSkill(202);
    active.parameters.push_back(fixture::replace(fire::MagazineCapacity, 12));
    auto catalog = Catalog::compile({*base->findAction(10)}, {*base->findEquipment(101)}, {active}).value();
    Runtime runtime(catalog);
    CHECK(runtime.addEquipment(fixture::actor, fixture::pistol, 101).has_value());
    CHECK(runtime.equip(fixture::actor, fixture::pistol).has_value());
    CHECK(runtime.grant(fixture::actor, 202, 1).has_value());
    CHECK(runtime.fire({fixture::actor, 1}).has_value());
    CHECK(runtime.beginReload(fixture::actor, 2).has_value());
    const auto shot = runtime.fire({fixture::actor, 5, 202});
    CHECK(shot.has_value());
    if (!shot) return;
    CHECK(shot->resolved.value(fire::MagazineCapacity, Unit::Count).value() == 12);
    CHECK(shot->ammunitionRemaining == 5);
    Runtime restored(catalog);
    CHECK(restored.restoreCheckpoint(*runtime.checkpoint()).has_value());
}

TEST_CASE(quiescent_state_swap_publishes_candidate_and_rejects_reentrant_swap) {
    auto live=fixture::runtime(), candidate=fixture::runtime();
    CHECK_TRUE(candidate.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(candidate.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(live.swapState(candidate));
    CHECK_TRUE(live.equipment(fixture::pistol).has_value());
    CHECK_TRUE(candidate.equipment(fixture::pistol).error().code==Error::Missing);
    auto fired=live.fire({fixture::actor,1},[&](const FireEvent&)->Result<void>{
        CHECK_FALSE(live.swapState(candidate));
        CHECK_TRUE(live.equipment(fixture::pistol).has_value());
        return {};
    });
    CHECK_TRUE(fired.has_value());
}
TEST_CASE(equipment_can_be_unequipped_and_removed_without_erasing_other_grants) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::automatic,102).has_value());
    CHECK_TRUE(runtime.grant(fixture::actor,202,1).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.unequip(fixture::actor).has_value());
    CHECK_TRUE(runtime.unequip(fixture::actor).has_value());
    CHECK_FALSE(runtime.equipped(fixture::actor)->has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::automatic).has_value());
    CHECK_TRUE(runtime.removeEquipment(fixture::actor,fixture::automatic).has_value());
    CHECK_FALSE(runtime.equipped(fixture::actor)->has_value());
    CHECK_TRUE(runtime.equipment(fixture::pistol).has_value());
    CHECK_TRUE(runtime.skill(fixture::actor,202).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,1}).error().code==Error::Missing);
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,1}).has_value());
    CHECK_TRUE(runtime.removeEquipment(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.equipment(fixture::pistol).error().code==Error::Missing);
    CHECK_TRUE(runtime.removeEquipment(fixture::actor,fixture::pistol).error().code==Error::Missing);
}
TEST_CASE(equipment_revoke_validates_owner_and_rejects_reentrant_mutation) {
    auto runtime=fixture::runtime();
    const Identity other{1,11,1};
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.addEquipment(other,fixture::automatic,102).has_value());
    CHECK_TRUE(runtime.removeEquipment(other,fixture::pistol).error().code==Error::Missing);
    CHECK_TRUE(runtime.equipment(fixture::pistol).has_value());
    CHECK_TRUE(runtime.unequip({1,999,1}).error().code==Error::Missing);
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    auto fired=runtime.fire({fixture::actor,1},[&](const FireEvent&)->Result<void>{
        CHECK_TRUE(runtime.unequip(fixture::actor).error().code==Error::Busy);
        CHECK_TRUE(runtime.removeEquipment(fixture::actor,fixture::pistol).error().code==Error::Busy);
        return {};
    });
    CHECK_TRUE(fired.has_value());
    CHECK_TRUE(runtime.equipment(fixture::pistol).has_value());
    CHECK_TRUE(runtime.equipped(fixture::actor)->has_value());
}
TEST_CASE(equipment_transfer_preserves_magazine_cadence_and_rejects_conflicts_atomically) {
    auto runtime=fixture::runtime();
    const Identity other{1,11,1};
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    const auto shot=runtime.fire({fixture::actor,1}).value();
    CHECK_TRUE(runtime.addEquipment(other,fixture::automatic,102).has_value());
    CHECK_TRUE(runtime.equip(other,fixture::automatic).has_value());
    CHECK_TRUE(runtime.transferEquipment(fixture::actor,other,fixture::pistol,true)
        .error().code==Error::Busy);
    CHECK_TRUE(runtime.equipment(fixture::pistol)->owner==fixture::actor);
    CHECK_TRUE(runtime.equipped(fixture::actor)->value()==fixture::pistol);
    CHECK_TRUE(runtime.transferEquipment({1,999,1},other,fixture::pistol)
        .error().code==Error::Missing);
    CHECK_TRUE(runtime.equipment(fixture::pistol)->owner==fixture::actor);
    CHECK_TRUE(runtime.unequip(other).has_value());
    CHECK_TRUE(runtime.transferEquipment(fixture::actor,other,fixture::pistol,true).has_value());
    CHECK_FALSE(runtime.equipped(fixture::actor)->has_value());
    CHECK_TRUE(runtime.equipped(other)->value()==fixture::pistol);
    const auto transferred=runtime.equipment(fixture::pistol).value();
    CHECK_TRUE(transferred.owner==other);
    CHECK_TRUE(transferred.ammunition==shot.ammunitionRemaining);
    CHECK_TRUE(transferred.nextFireTick==shot.nextFireTick);
    CHECK_TRUE(runtime.fire({fixture::actor,5}).error().code==Error::Missing);
    CHECK_TRUE(runtime.fire({other,2}).error().code==Error::Cooldown);
    CHECK_TRUE(runtime.fire({other,5}).has_value());
}
TEST_CASE(equipment_transfer_keeps_in_progress_reload) {
    auto runtime=fixture::runtime();
    const Identity other{1,11,1};
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,1}).has_value());
    CHECK_TRUE(runtime.beginReload(fixture::actor,2).has_value());
    const auto before=runtime.equipment(fixture::pistol).value();
    CHECK_TRUE(runtime.transferEquipment(fixture::actor,other,fixture::pistol,true).has_value());
    const auto after=runtime.equipment(fixture::pistol).value();
    CHECK_TRUE(after.owner==other);
    CHECK_TRUE(after.ammunition==before.ammunition);
    CHECK_TRUE(after.reloading && after.reloadUntil==before.reloadUntil);
    CHECK_TRUE(runtime.fire({other,4}).error().code==Error::Busy);
    CHECK_TRUE(runtime.fire({other,5}).has_value());
}
TEST_CASE(checkpoint_restores_ammo_cadence_skill_cooldown_and_rejects_invalid_state_atomically) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.grant(fixture::actor,202,1).has_value());
    auto first=runtime.fire({fixture::actor,1,202}).value();
    auto saved=runtime.checkpoint().value();
    auto wire=encodeRuntimeCheckpoint(saved).value();
    saved=decodeRuntimeCheckpoint(wire).value();
    CHECK_FALSE(decodeRuntimeCheckpoint(R"({"version":2})").has_value());
    auto invalid=saved;
    invalid.equipment.front().ammunition=-1;
    CHECK_FALSE(runtime.restoreCheckpoint(invalid).has_value());
    CHECK_TRUE(runtime.equipment(fixture::pistol)->ammunition==first.ammunitionRemaining);
    auto restored=fixture::runtime();
    CHECK_TRUE(restored.restoreCheckpoint(saved).has_value());
    CHECK_TRUE(restored.equipment(fixture::pistol)->ammunition==first.ammunitionRemaining);
    CHECK_TRUE(restored.fire({fixture::actor,2,202}).error().code==Error::Cooldown);
    CHECK_TRUE(restored.fire({fixture::actor,9,202})->execution==saved.nextExecution);
}
TEST_CASE(shared_fire_behavior_preserves_each_weapon_state) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::automatic,102).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    auto first=runtime.fire({fixture::actor,1}).value();
    CHECK_TRUE(first.amount==10 && first.ammunitionRemaining==5 && first.nextFireTick==5);
    CHECK_TRUE(runtime.fire({fixture::actor,2}).error().code==Error::Cooldown);
    auto second=runtime.fire({fixture::actor,5}).value();
    CHECK_TRUE(second.streak==2 && second.nextFireTick==8 && second.ammunitionRemaining==4);
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::automatic).has_value());
    auto other=runtime.fire({fixture::actor,6}).value();
    CHECK_TRUE(other.ammunitionRemaining==11 && other.nextFireTick==9);
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.equipment(fixture::pistol)->ammunition==4);
    CHECK_TRUE(runtime.fire({fixture::actor,10})->streak==1);
}
TEST_CASE(failed_precommit_keeps_ammo_cooldown_and_execution_identity) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    auto denied=runtime.fire({fixture::actor,1},[](const FireEvent&)->Result<void>{
        return std::unexpected(Diagnostic{Error::Empty,"no resource",{}});
    });
    CHECK_TRUE(denied.error().code==Error::Empty);
    CHECK_TRUE(runtime.equipment(fixture::pistol)->ammunition==6);
    auto fired=runtime.fire({fixture::actor,1}).value();
    CHECK_TRUE(fired.execution==1 && fired.ammunitionRemaining==5);
}
TEST_CASE(skill_level_and_cooldown_are_character_owned) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::automatic,102).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.grant(fixture::actor,201,1).has_value());
    CHECK_TRUE(runtime.grant(fixture::actor,202,1).has_value());
    auto first=runtime.fire({fixture::actor,1,202}).value();
    CHECK_TRUE(first.amount==10 && first.projectiles==1);
    CHECK_TRUE(runtime.setLevel(fixture::actor,201,3).has_value());
    CHECK_TRUE(runtime.setLevel(fixture::actor,202,3).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::automatic).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,6,202}).error().code==Error::Cooldown);
    auto second=runtime.fire({fixture::actor,9,202}).value();
    CHECK_TRUE(second.amount==14 && second.projectiles==3);
    CHECK_TRUE(first.amount==10 && first.projectiles==1);
    CHECK_TRUE(runtime.skill(fixture::actor,202)->nextReadyTick==17);
}
TEST_CASE(reload_and_reentrancy_have_explicit_boundaries) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,1}).has_value());
    CHECK_TRUE(runtime.beginReload(fixture::actor,2).has_value());
    CHECK_TRUE(runtime.fire({fixture::actor,4}).error().code==Error::Busy);
    CHECK_TRUE(runtime.fire({fixture::actor,5})->ammunitionRemaining==5);
    auto inner=runtime.fire({fixture::actor,9},[&](const FireEvent&)->Result<void>{
        CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).error().code==Error::Busy);
        return {};
    });
    CHECK_TRUE(inner.has_value());
}
TEST_CASE(area_skill_has_character_cooldown_and_does_not_change_weapon_resolution) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(runtime.grant(fixture::actor,303,1).has_value());
    auto first=runtime.activate({fixture::actor,1,303}).value();
    CHECK_TRUE(first.activeSkill==303 && first.resolved.cost->second==10);
    CHECK_TRUE(runtime.skill(fixture::actor,303)->nextReadyTick==7);
    CHECK_TRUE(runtime.fire({fixture::actor,1}).has_value());
    CHECK_TRUE(runtime.activate({fixture::actor,2,303}).error().code==Error::Cooldown);
    CHECK_TRUE(runtime.setLevel(fixture::actor,303,3).has_value());
    auto denied=runtime.activate({fixture::actor,7,303},[](const ActivationEvent&)->Result<void>{
        return std::unexpected(Diagnostic{Error::Empty,"resource empty",{}});
    });
    CHECK_TRUE(denied.error().code==Error::Empty);
    CHECK_TRUE(runtime.skill(fixture::actor,303)->nextReadyTick==7);
    auto second=runtime.activate({fixture::actor,7,303}).value();
    CHECK_TRUE(second.execution==3 && runtime.skill(fixture::actor,303)->nextReadyTick==11);
}
TEST_CASE(derived_release_freezes_level_equipment_and_bounded_emitter_identity) {
    auto runtime=fixture::runtime();
    CHECK_TRUE(runtime.addEquipment(fixture::actor,fixture::pistol,101).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    auto granted=runtime.grant(fixture::actor,404,1);
    if(!granted)throw std::runtime_error(granted.error().message);
    auto cast=runtime.activate({fixture::actor,1,404}).value();
    DerivedDefinition definition;
    definition.sourceLoss=SourceLossPolicy::ContinueFromSnapshot;
    definition.stages={{.id=1,.kind=DeliveryKind::Fragment,.emitters=3,
        .amountParameter=2,.lifetimeTicks=20}};
    auto released=makeDerivedRelease(definition,cast,*runtime.equipped(fixture::actor),
        runtime.skill(fixture::actor,404)->level,7,fixture::actor.domain,1).value();
    CHECK_TRUE(released.emissions.size()==3 && released.stages[0].amount==3);
    CHECK_TRUE(released.source->equipment==fixture::pistol && released.source->team==7);
    CHECK_TRUE(released.emissions[0].source==released.emissions[2].source);
    CHECK_TRUE(released.emissions[0].emitter!=released.emissions[1].emitter);
    CHECK_TRUE(runtime.setLevel(fixture::actor,404,3).has_value());
    CHECK_TRUE(runtime.equip(fixture::actor,fixture::pistol).has_value());
    CHECK_TRUE(released.source->skillLevel==1 && released.stages[0].amount==3);
    CHECK_TRUE(released.source->resolved.value(2,Unit::Amount).value()==3);
    definition.stages.push_back(definition.stages.front());
    CHECK_TRUE(validateDerived(definition).error().code==Error::Invalid);
}
TEST_SUITE_END
