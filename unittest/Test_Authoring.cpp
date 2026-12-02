#include <AYTest.h>
#include <AYAbility/Authoring.h>
#include <limits>

using namespace ayt::ability;
TEST_SUITE(AbilityAuthoringTests)
TEST_CASE(authoring_rejects_lossy_integer_and_enum_conversions) {
    const auto load = [](std::string version, std::string id, std::string amount,
                         std::string unit = "0") {
        return loadAuthoring("{\"version\":" + version + ",\"actions\":[{\"id\":"
            + id + ",\"behaviorId\":1,\"defaults\":[{\"id\":1,\"unit\":"
            + unit + ",\"value\":" + amount + "}]}]}");
    };
    const auto upper = load("1", "18446744073709551615", "9223372036854775807");
    CHECK(upper.has_value());
    if (upper) {
        CHECK(upper->actions.front().id == std::numeric_limits<Id>::max());
        CHECK(upper->actions.front().defaults.front().value == std::numeric_limits<Value>::max());
    }
    CHECK(load("1", "1", "-9223372036854775808").has_value());
    CHECK(!load("1.5", "1", "12").has_value());
    CHECK(!load("4294967297", "1", "12").has_value());
    CHECK(!load("1", "-1", "12").has_value());
    CHECK(!load("1", "1", "12.75").has_value());
    CHECK(!load("1", "1", "9223372036854775808").has_value());
    CHECK(!load("1", "1", "-9223372036854775809").has_value());
    CHECK(!load("1", "1", "12", "4294967296").has_value());
    CHECK(!decodeRuntimeCheckpoint(R"({"version":1.5,"nextExecution":1,"actors":[],"equipment":[]})").has_value());
    CHECK(!decodeRuntimeCheckpoint(R"({"version":1,"nextExecution":-1,"actors":[],"equipment":[]})").has_value());
}
TEST_CASE(delivery_profiles_reject_unknown_signed_collision_responses) {
    Delivery2DProfile profile2D;
    Delivery3DProfile profile3D;
    CHECK(validateDelivery2DProfile(profile2D).has_value());
    CHECK(validateDelivery3DProfile(profile3D).has_value());
    profile2D.obstacle = static_cast<CollisionResponse2D>(-1);
    profile3D.obstacle = static_cast<CollisionResponse3D>(-1);
    CHECK(!validateDelivery2DProfile(profile2D).has_value());
    CHECK(!validateDelivery3DProfile(profile3D).has_value());
    profile2D.obstacle = CollisionResponse2D::PassThrough;
    profile3D.obstacle = CollisionResponse3D::PassThrough;
    profile2D.target = static_cast<CollisionResponse2D>(-1);
    profile3D.target = static_cast<CollisionResponse3D>(-1);
    CHECK(!validateDelivery2DProfile(profile2D).has_value());
    CHECK(!validateDelivery3DProfile(profile3D).has_value());
}
TEST_CASE(versioned_document_roundtrips_and_validates_references) {
    AuthoringDocument authored;
    authored.actions={
        {.id=10,.behaviorId=fire::Behavior,.defaults={
            {fire::Amount,Unit::Amount,10},{fire::IntervalTicks,Unit::Ticks,4},
            {fire::MinimumIntervalTicks,Unit::Ticks,2},
            {fire::IntervalStepTicks,Unit::Ticks,1},
            {fire::StreakResetTicks,Unit::Ticks,4},
            {fire::MagazineCapacity,Unit::Count,6},
            {fire::ReloadTicks,Unit::Ticks,3},
            {fire::Projectiles,Unit::Count,1},
            {fire::SkillCooldownTicks,Unit::Ticks,0}}},
        {.id=20,.behaviorId=derived::Behavior,.defaults={
            {derived::CooldownTicks,Unit::Ticks,6},{55,Unit::Amount,4}}}};
    authored.equipment={{.id=101,.action=10}};
    authored.skills={{.id=202,.action=20,.kind=SkillKind::Active,.maxLevel=3,
        .parameters={{55,PatchOp::Replace,{.mode=TrackMode::Curve,
            .curve={{1,4},{3,10}}}}}}};
    authored.fireDeliveries={{101,{.stages={{.id=1,.amountParameter=fire::Amount,
        .emittersParameter=fire::Projectiles}}}}};
    authored.derivedSkills={{202,{.stages={{.id=1,.amountParameter=55}}}}};
    authored.delivery2D={{10,1,{.velocity={120.0f,0.0f,0.0f},
        .obstacle=CollisionResponse2D::PassThrough}},
        {20,1,{.radius=1.0f}}};
    authored.delivery3D={{10,1,{.velocity={120.0f,0.0f,0.0f},
        .target=CollisionResponse3D::PassThrough,
        .usePenetrationBudget=true,.penetrationBudget=6.0f}}};
    auto saved=saveAuthoring(authored);
    CHECK_TRUE(saved.has_value());
    auto loaded=loadAuthoring(*saved);
    CHECK_TRUE(loaded.has_value());
    CHECK_TRUE(loaded->actions.size()==2 && loaded->derivedSkills.size()==1);
    CHECK_TRUE(loaded->delivery2D[0].profile.obstacle==CollisionResponse2D::PassThrough);
    CHECK_TRUE(loaded->delivery3D[0].profile.usePenetrationBudget);
    CHECK_TRUE(loaded->delivery3D[0].profile.penetrationBudget==6.0f);
    CHECK_TRUE(loaded->skills[0].parameters[0].values.curve[1].value==10);
    auto savedAgain=saveAuthoring(*loaded);
    CHECK_TRUE(savedAgain && *savedAgain==*saved);
    loaded->delivery2D[0].stage=999;
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->delivery2D[0].stage=1;
    loaded->delivery2D[0].profile.velocity[0]=std::numeric_limits<float>::infinity();
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->delivery2D[0].profile.velocity[0]=120.0f;
    loaded->delivery3D[0].profile.penetrationBudget=-1.0f;
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->delivery3D[0].profile.penetrationBudget=6.0f;
    loaded->version=2;
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->version=1;loaded->derivedSkills[0].owner=999;
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->derivedSkills[0].owner=202;
    loaded->derivedSkills[0].definition.stages.push_back({.id=2,
        .trigger=StageTrigger::FirstConfirmedHit,.predecessor=999});
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->derivedSkills[0].definition.stages.pop_back();
    loaded->derivedSkills[0].definition.stages[0].operation=StageOperation::OwnedEffect;
    loaded->derivedSkills[0].definition.stages[0].amountParameter=0;
    loaded->derivedSkills[0].definition.stages[0].effect=700;
    CHECK_FALSE(compileAuthoring(*loaded).has_value());
    loaded->effectReferences={700};
    CHECK_TRUE(compileAuthoring(*loaded).has_value());
    CHECK_FALSE(loadAuthoring(R"({"version":1,"actions":[{"id":"wrong"}]})").has_value());
}
TEST_CASE(area_skill_2d_roundtrips_and_rejects_invalid_bindings) {
    AuthoringDocument authored;
    authored.actions={{.id=20,.behaviorId=area::Behavior,
        .defaults={{area::CooldownTicks,Unit::Ticks,6}}}};
    authored.skills={{.id=303,.action=20,.kind=SkillKind::Active}};
    authored.effectReferences={901};
    authored.areaSkills2D={{.skill=303,.effect=901,.radius=2.5f,
        .offset={0.5f,0.0f},.intent=0,.allowed=2,
        .requireSelected=true,.selectionKey="party-selected"}};
    auto saved=saveAuthoring(authored);
    CHECK_TRUE(saved.has_value());
    auto loaded=loadAuthoring(*saved);
    CHECK_TRUE(loaded.has_value());
    CHECK_TRUE(loaded->areaSkills2D.size()==1);
    CHECK_TRUE(loaded->areaSkills2D[0].selectionKey=="party-selected");
    CHECK_TRUE(saveAuthoring(*loaded).value()==*saved);
    auto invalid=authored;
    invalid.areaSkills2D[0].effect=902;
    CHECK_FALSE(compileAuthoring(invalid).has_value());
    invalid=authored;invalid.areaSkills2D[0].skill=0;
    CHECK_FALSE(compileAuthoring(invalid).has_value());
    invalid=authored;invalid.areaSkills2D[0].selectionKey.clear();
    CHECK_FALSE(compileAuthoring(invalid).has_value());
    invalid=authored;invalid.areaSkills2D[0].radius=0;
    CHECK_FALSE(compileAuthoring(invalid).has_value());
    invalid=authored;invalid.areaSkills2D.push_back(authored.areaSkills2D[0]);
    CHECK_FALSE(compileAuthoring(invalid).has_value());
}
TEST_SUITE_END
