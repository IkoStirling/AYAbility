#include <AYTest.h>
#include "Fixtures.h"
#include <array>
#include <limits>

TEST_SUITE(AbilityDefinitionTests)
TEST_CASE(equipment_and_skill_layers_are_distinct) {
    auto catalog=fixture::catalog();
    const std::array levels{SkillLevel{201,3},SkillLevel{202,2}};
    auto pistol=catalog->resolve(10,101,levels,202).value();
    auto automatic=catalog->resolve(10,102,levels,202).value();
    CHECK_TRUE(pistol.value(fire::Amount,Unit::Amount).value()==14);
    CHECK_TRUE(automatic.value(fire::Amount,Unit::Amount).value()==14);
    CHECK_TRUE(pistol.value(fire::IntervalTicks,Unit::Ticks).value()==4);
    CHECK_TRUE(automatic.value(fire::IntervalTicks,Unit::Ticks).value()==3);
    CHECK_TRUE(pistol.value(fire::Projectiles,Unit::Count).value()==2);
    CHECK_TRUE(pistol.cost && pistol.cost->first=="mana" && pistol.cost->second==5);
    CHECK_TRUE(pistol.hasFeature(900) && pistol.hasFeature(901));
    CHECK_TRUE(!catalog->resolve(10,101,levels).value().hasFeature(901));
}
TEST_CASE(levels_resolve_from_table_and_curve_without_mutating_definitions) {
    auto catalog=fixture::catalog();
    const std::array before{SkillLevel{201,1},SkillLevel{202,1}};
    const std::array after{SkillLevel{201,3},SkillLevel{202,3}};
    auto old=catalog->resolve(10,101,before,202).value();
    auto upgraded=catalog->resolve(10,101,after,202).value();
    CHECK_TRUE(old.value(fire::Amount,Unit::Amount).value()==10);
    CHECK_TRUE(old.value(fire::Projectiles,Unit::Count).value()==1);
    CHECK_TRUE(upgraded.value(fire::Amount,Unit::Amount).value()==14);
    CHECK_TRUE(upgraded.value(fire::Projectiles,Unit::Count).value()==3);
    CHECK_TRUE(old.value(fire::Amount,Unit::Amount).value()==10);
}
TEST_CASE(invalid_content_rejects_missing_parameters_and_bad_growth) {
    ActionDefinition action{.id=1,.behaviorId=1,.defaults={{1,Unit::Amount,10}}};
    EquipmentActionConfig badEquipment{.id=2,.action=1,.parameters={fixture::replace(4,1)}};
    CHECK_TRUE(Catalog::compile({action},{badEquipment},{}).error().code==Error::Missing);
    SkillDefinition badTable{.id=3,.action=1,.maxLevel=3,
        .parameters={{1,PatchOp::Replace,{.mode=TrackMode::Table,.table={1,2}}}}};
    CHECK_TRUE(Catalog::compile({action},{},{badTable}).error().code==Error::Invalid);
    SkillDefinition badCurve{.id=3,.action=1,.maxLevel=3,
        .parameters={{1,PatchOp::Replace,{.mode=TrackMode::Curve,.curve={{1,2},{1,3},{3,4}}}}}};
    CHECK_TRUE(Catalog::compile({action},{},{badCurve}).error().code==Error::Invalid);
}
TEST_CASE(duplicate_skill_and_locked_feature_are_rejected) {
    auto catalog=fixture::catalog();
    const std::array duplicate{SkillLevel{201,1},SkillLevel{201,2}};
    CHECK_TRUE(catalog->resolve(10,101,duplicate).error().code==Error::Duplicate);
    const std::array passiveOnly{SkillLevel{201,2}};
    CHECK_TRUE(catalog->resolve(10,101,passiveOnly,202).error().code==Error::Missing);
    CHECK_TRUE(!catalog->resolve(10,101,passiveOnly).value().hasFeature(900));
}
TEST_CASE(exclusivity_includes_features_from_the_base_action) {
    ActionDefinition action{.id=1,.behaviorId=1,.features={{10,0,6,1}}};
    SkillDefinition skill{.id=2,.action=1,.features={{20,0,6,1}}};
    const std::array levels{SkillLevel{2,1}};
    const auto catalog=Catalog::compile({action},{},{skill}).value();
    CHECK(catalog->resolve(1,0,{}).value().hasFeature(10));
    const auto mixed=catalog->resolve(1,0,levels);
    CHECK(!mixed.has_value() && mixed.error().code==Error::Invalid);

    action.features.push_back({11,0,6,1});
    const auto baseConflict=Catalog::compile({action},{},{}).value()->resolve(1,0,{});
    CHECK(!baseConflict.has_value() && baseConflict.error().code==Error::Invalid);
}
TEST_CASE(basis_point_multiplication_checks_the_scaled_integer_result) {
    const auto resolve = [](Value value, Value factor) -> Result<Value> {
        ActionDefinition action{.id=1,.behaviorId=1,.defaults={{1,Unit::Amount,value}}};
        EquipmentActionConfig equipment{.id=2,.action=1,
            .parameters={{1,PatchOp::MultiplyBasisPoints,fixture::constant(factor)}}};
        const auto result=Catalog::compile({action},{equipment},{}).value()->resolve(1,2,{});
        if (!result) return std::unexpected(result.error());
        return result->value(1,Unit::Amount);
    };
    constexpr auto maximum = std::numeric_limits<Value>::max();
    constexpr auto minimum = std::numeric_limits<Value>::min();
    CHECK(resolve(maximum, 10000).value() == maximum);
    CHECK(resolve(minimum, 10000).value() == minimum);
    CHECK(resolve(maximum, 5000).value() == maximum / 2);
    CHECK(resolve(minimum, 5000).value() == minimum / 2);
    CHECK(resolve(-3, 5000).value() == -1);
    CHECK(resolve(1, maximum).value() == maximum / 10000);
    const auto overflow = resolve(maximum, 10001);
    CHECK(!overflow.has_value() && overflow.error().code == Error::Overflow);
}
TEST_SUITE_END
