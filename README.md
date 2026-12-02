# AYAbility

完整测试层包含已构建的 Entity、Physics2D 和 Physics3D 集成分区。
`unittest/test-features.json` 在 CMake 生成阶段根据实际测试 target 记录可用分区，
清单审计只比较本配置编译的用例。

Local-only, no-remote action and skill runtime. Core resolves definitions and
executes headless Fire, Area and Derived behaviors. Fire uses distinct
equipment configurations; equipment instances own ammunition/cadence, while actor
skill grants own levels and skill cooldowns. All time inputs are caller-supplied
fixed Sim ticks. Author definitions are immutable after catalog compilation and
each accepted fire returns an owned resolved snapshot.

Inventory owners may call `AbilitySystem::unequip(actor)` before moving an item
out of an equipment slot, then `removeEquipment(actor, instance)` when its
ownership transfer commits. The headless `Runtime` exposes matching methods.
Removal validates the current actor, clears selection when needed and preserves
other equipment and skill grants; it does not retroactively cancel released
casts. Removing and re-adding an instance starts fresh ammunition and cadence
state. Persist or transfer those values explicitly if gameplay treats them as
part of the item instance.
`transferEquipment(from, to, instance, equipOnArrival)` changes ownership
within one Ability runtime while preserving ammunition, reload and cadence.
An occupied destination selection rejects `equipOnArrival` before mutation.
Inventory and Ability are separate commit domains: validate both, commit the
inventory transfer, then transfer Ability ownership; roll back the inventory
transaction if Ability rejects before publishing the result.
For the optional AYInventory equipment projection, `Runtime::swapState` publishes
a fully checked candidate without allocation at a quiescent Sim boundary. It
returns false during a fire pre-commit hook and does not mutate either runtime.
The projection can preserve an item's ammo while stowed and transfer it with
its stable Ability binding when another actor equips it.

The optional `AYAbility_Action3DExample` demonstrates one headless fixed-step
attack and dodge: Ability accepts input and charges a resource, Animation
extracts root translation and composes evaluated hand sockets, Physics sweeps the capsule
and two hand contact lanes, Combat stages both targets in one low-level numerical batch with hit receipts, and a cancel stops the dodge before
the following step. `FixedActionTimeline` supplies reusable data-defined
windup/active/recovery lengths, ordered tick markers, a one-slot final-window
input buffer, cancellation and snapshot restore. It accepts an already charged
Ability execution. Authored `cancelWindows` can allow only named follow-up
actions on chosen ticks: precheck with `canCancelInto`, charge the new Ability
cost, then call `transition` before `step` on that tick. The old action's
buffer is discarded, and failure leaves the timeline unchanged. Forced hit
stun or script interruption still uses `cancel`.
Optional authored `hitWindows` name independent hit channels within the Active
phase. Each frame returns active IDs and absolute half-open tick bounds; the
host uses those bounds to authorize physics queries and can use the ID as a
Combat `HitScope::Segment` for per-channel target deduplication. The host owns
one ledger interval covering its chosen action span. Windows enter the content fingerprint only when present, so
older definitions and checkpoints remain compatible.
`previewStep(tick)` exposes the same next-frame cues and hit windows without
advancing time, so animation and collision can prepare their completed pose
before the final `step` or combined Combat settlement. Keep this actor's
timeline unchanged between preview and commit.
When the game also links `AYCombat::Stats`, optional
`AYCombat/Action3DBatch.h` advances a timeline tick and settles up to 64
ordered hits together. Its pure query runs only for active authored windows;
each request must carry that tick, execution and window ID. Query or Combat
failure restores the previous timeline checkpoint as well as leaving Combat
owners unchanged. Animation, physical movement and Entity publication are
still the game's responsibility.
For a previewed frame, pass its pre-preview `FixedActionSnapshot` to the
combined adapter; a changed timeline is rejected before the hit query.
Buffered input is only intent and is charged when the host
starts its next action. The host still owns Entity mapping, animation, movement
and hit settlement. Each `step(tick)` advances exactly one fixed tick.
Compilation rejects duplicate marker IDs on the same action tick. Snapshot
restore rejects a still-running action at its already-completed final tick;
cancel and a new accepted start may share the next unprocessed tick.
The headless scenario also checks a buffered dodge whose Ability resource
precommit fails: it stays idle without spending resources or moving the capsule.

`AYAbility/FixedActionDocument.h` adds a bounded version-1 JSON authoring path
for these phase definitions. It validates the same timeline rules, canonicalizes
action and marker order, and rejects unknown fields. It can optionally carry
cancel windows with `[startOffset,endOffset)` and allowed
next action IDs. Older documents without windows retain their canonical JSON
and definition fingerprint. The separate file `examples/action3d.timeline.json`
is accepted by `AYAbility_Action3DExample`
as an optional command-line argument. Marker meanings, Ability bindings,
animations and hit queries remain in the host. This document holds no runtime
handles or checkpoint state.

`Catalog::compile` validates typed numeric parameters, constant/table/curve
progression, feature unlocks and references. `Runtime::fire` can call an optional
pre-commit hook for one external atomic cost; failure leaves local ammunition,
cooldowns and execution identity unchanged. A successful shot consumes ammunition
even if a later target interaction misses. The hook must not reenter Runtime.

Optional World integration installs a World-owned AbilitySystem over Stats and
Combat. It charges active skill resource costs through Stats, rejects dead or
stunned actors before spending, and settles selected targets through Combat.
Use `registerAbilityGameplayComponents` before sealing the registry and
`installAbility(world, catalog)` after creating the World. The simple entry is
`AbilitySystem::fireAt`; target settlement errors are returned after the shot
has fired. Each targeted projectile uses one shared Combat attack with a distinct
segment/request identity. Combat retains the actor, equipment provider, ability
content and release instance in its source snapshot. `FireActionResult::hits`
keeps simple results, while `settlements` exposes the corresponding full outcomes.

An active character skill may instead use the Area behavior, with its own cost
and cooldown and no equipment requirement. The composition root registers its
Combat area definition and candidate-provider factory via `configureAreaSkill`.
Gameplay then calls `castArea(actor, skill)` or `stopArea(areaId)`. Combat owns
membership and effect lifetimes, including source-death cleanup. A Combat effect
binding may choose KeepCurrent, RestoreSnapshot, or RestoreNetDelta when a
life-capacity modifier ends; Stats publishes removal and current restoration
atomically. Overlapping exact-restoration effects on the same life pool reject.
With the optional 2D adapter, `configureAreaSkill2D` accepts a source-following
circle radius, XY offset, physics layer mask and optional dynamic selection
predicate. The source needs a Transform; targets need current 2D RigidBody
bindings. Box2D supplies complete overlap candidates on each fixed Sim step,
while Combat rechecks selection, relations and effects. If the permission requires
selection, a predicate must be configured. World and PhysicsManager must outlive
the area. Gameplay still calls only `castArea(actor, skill)`.

Fire delivery and Derived active skills share one bounded stage timeline.
Configure a fire equipment configuration with `configureFireDelivery`, then call
`fireDelivered(actor, optionalSkill)`; an active Derived skill instead calls
`castDerived(actor, skill)`. Both freeze the resolved values, source and emitter
identities, charge Stats once, and open Combat hit windows before publishing
commands. Stages can start on release, first confirmed hit or predecessor end,
with fixed-tick delays. Contact positions propagate into dependent stages, so
an explosion can originate at the actual impact. Damage, heal, non-HP attribute
increase/decrease/set and Combat-owned effects use explicit target masks.
Multiple emitters in one stage share a hit window; each stage has its own.
`finishDerivedEmitter` and `cancelDerivedCast` close windows early.

`AYAbility::Physics2D` is an optional real Box2D adapter. Install it after
Ability with `installAbility2D(world, ability, physicsManager, document)`;
the document supplies validated world-space stage velocity, radius, query layer
and physical collision responses. The advanced overload accepts manual profiles.
It drains Ability's
emissions during fixed Sim, raycasts moving contact/fragment/return stages,
overlaps explosion/hazard stages, maps 2D bodies to Entity targets, and reports
hits back to Ability. Keep the physics manager alive through World shutdown.
Moving stages can ignore their source body, stop at or pass through obstacles,
and stop at or pierce Combat targets. Cancelled/expired emitters are discarded
before further physics queries; hazard overlap stops when its stage ends.
Register Entity physics components before sealing the component registry and
attach each target's 2D `RigidBodyComponent` to its actual Box2D body handle.
The default source-loss policy cancels on death/destruction;
`ContinueFromSnapshot` allows detached numeric hits. Explicit Stats recipes
that need live source attributes, attribute Set and Combat-owned effect stages
require a live source.

`AYAbility::Authoring` loads and saves a version-1 loose JSON document containing
actions, equipment configurations, skill growth tracks and stage definitions.
`compileAuthoring` validates references and units before installation;
`installAbility(world, document)` installs the catalog and delivery definitions
together. Combat effect references are declared in the document and bound to
actual Combat effect definitions at composition time. A failed parse or compile
does not mutate an already installed catalog.

An Actor class can author repeatable `AbilityEquipmentComponent` and
`AbilitySkillComponent` instances alongside Stats and Combat. Each equipment
instance names a configuration and one may set `equipped`; each skill instance
names a skill and level. `registerAbilityGameplayComponents` registers all four
component types. The first Ability action hydrates them immediately, including
after Actor/Scene loading before the first Sim tick. Changing an instance's
display name never changes gameplay identity. Equipment configuration and skill
grants must exist in the installed catalog; duplicate grants or multiple equipped
slots are rejected. These components are authoring defaults, not live ammo or
cooldown checkpoints.

Reload completion fills the magazine using the current persistent equipment
capacity. Active modifiers still apply to the shot that completes the reload.

`Runtime::checkpoint` captures live equipment ammo, streak, reload progress and
character skill cooldowns as owned data. `encodeRuntimeCheckpoint` and
`decodeRuntimeCheckpoint` provide a versioned JSON payload; restore validates
all actor/equipment identities and catalog references before replacing state.
This is the headless Ability portion of a gameplay save. Active stage emissions,
Combat effects and Stats current values require their own coordinated snapshots.

Box2D contact delivery can map an exact `ColliderHandle` to a Combat part ID with
`Ability2DDeliverySystem::setHitPart`. The physics query validates that collider's
generation. This supports distinct hit parts on multiple shapes of one body;
whole-body overlap stages still report part zero.

`ComboTracker` is independent fixed-tick sequence content. Configure definitions
with `AbilitySystem::configureCombos`; accepted releases record skill IDs or
unskilled action IDs and return completed combo events. A rejected release does
not advance a combo. Content decides what a completed combo triggers.

`AYAbility::Physics3D` is an optional Jolt adapter. `delivery3D` profiles in the
same authoring document specify world-space velocity, radius and collision
responses. `installAbility3D(world, physicsManager, document, effects)` preflights
the profiles and installs Ability/Combat/Stats; gameplay still uses `castDerived`
or `fireDelivered`. A World installs either the 2D or the 3D adapter because both
consume the same emissions. Jolt contact rays now report exact colliders even
within a compound. At composition time, `Ability3DDeliverySystem::setHitPart`
maps each live collider to a Combat part ID; zero removes a mapping. Unmapped
contacts and body-only overlap stages use part zero. Rebind after collider/world
replacement; `bind` clears mappings. Keep PhysicsManager alive through World shutdown.
Moving stages now use one finite Jolt multi-hit query per fixed step. Authored
target and obstacle Stop/PassThrough responses consume sorted contacts in order;
source-body exclusion happens inside the physics query. A segment over 10000
units or more than 32 contacts records an error and does not advance that
projectile on the failed step. Combat still owns permission and damage rules.
An optional `usePenetrationBudget`/`penetrationBudget` stage pair starts each
emitter with a finite budget. The Host binds nonnegative cost to each exact
collider with `setSurfaceResistance`; unmapped surfaces cost zero. On a
PassThrough contact, enough remaining budget pays the cost and carries forward
across fixed steps. Insufficient budget stops after the current target hit.
An authored `SurfaceMedium3D` may instead be bound with `setSurfaceMedium`.
It estimates traveled thickness as configured thickness divided by the
absolute incidence cosine (clamped for grazing hits), then charges fixed plus
per-unit resistance. The most recent fixed-cost or medium binding wins for an
exact collider. Invalid bindings leave the previous setting untouched; rebind
clears both maps. Explicit Stop still stops. The normal is an entry-contact
approximation: no exit point, ricochet, material lookup or damage loss is inferred.

`configureAreaSkill3D` connects a code-defined active Area skill to the
source-following Jolt sphere or oriented-box provider. It validates query geometry and a
required selection predicate before replacing the skill binding. Gameplay
continues to call `castArea`; Combat owns current membership and effects.
The provider is not yet serialized in the version-1 authoring document.

An editor, arbitrary behavior graphs, full area release provenance, authored
3D area bindings and coordinated World checkpointing remain unimplemented.
The [execution plan](../../AYDocs/AYABILITY-IMPLEMENTATION-PLAN.md) tracks those
stages. The module is registered as a Git submodule and does not require renderer, input devices or
physics to build its Core.

## Editor diagnostic observations (2026-10-15)

The optional Physics2D/Physics3D delivery adapters record finite swept segments, area regions and actual settlement observations through PhysicsManager::debugDraw. A red target marker means Applied/allowed; denied, duplicate or failed reports remain distinct. This never changes hit reservation, permission, simulation cadence or gameplay callbacks.
Capture follows the shared debug lifetime, freeze and budget; disabled capture
has no retained history. Diagnostics are not checkpointed or serialized.

Verification: audited full inventory 37/37 passed, including actual 2D/3D
settlement debug markers. Report:
`out/debug-visualization-20261015/ability-full/0c5fe02b87bc4c8d902acf3e22eb4022/cases.json`.

## Debug content extension (2026-10-15)

AbilitySystem::debugRecords copies up to512 equipment/ammo/reload/fire/skill cooldown and delivery-stage rows from existing runtime state. Stage observations include trigger/predecessor/due/end/progress and hit/open/emitted flags. This const diagnostic entry never hydrates authored grants, drains emissions, advances ticks or changes costs. The optional editor Combat/stages category consumes these owned values.

Module-local regression sources were updated. Runtime tests and interactive editor acceptance are deferred by the current task request; previous validation reports cover the earlier baseline. These changes remain uncommitted until focused runtime checks are requested and pass.
