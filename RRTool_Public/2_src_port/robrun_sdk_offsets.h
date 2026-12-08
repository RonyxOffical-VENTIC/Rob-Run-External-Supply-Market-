/* Centralized supplemental SDK offsets verified against dumps/robrun_live_latest (2026-12-07, Il2CppDumper roytu v39 branch,
 * dumped from GameAssembly.dll dated 2026-12-04; metadata sanity FAB11BAF, version 39).
 * Shared across rr_game.c, rr_esp.c, rr_los.c, rr_sky.cpp and rr_hiding.h.
 */
#ifndef ROBRUN_SDK_OFFSETS_H
#define ROBRUN_SDK_OFFSETS_H

#define RR_OFF_WEM_CONTAINERS            0x20u  /* Models.Models.WorldEntities.WorldEntitiesModel._containers */
#define RR_OFF_WEM_DROPPED_LOOT          0x38u  /* Models.Models.WorldEntities.WorldEntitiesModel._loots */
#define RR_OFF_WEM_VEHICLE_LOOT          0x40u  /* Models.Models.WorldEntities.WorldEntitiesModel._vehicleLoots */
#define RR_OFF_WEM_DOORS                 0x48u  /* Models.Models.WorldEntities.WorldEntitiesModel._doors */
#define RR_OFF_WEM_CARS                  0x60u  /* Models.Models.WorldEntities.WorldEntitiesModel._cars */
#define RR_OFF_WEM_HELICOPTERS           0x68u  /* Models.Models.WorldEntities.WorldEntitiesModel._helicopters */
#define RR_OFF_WEM_RANDOM_LOOT           0xA0u  /* Models.Models.WorldEntities.WorldEntitiesModel._randomLootObjects */
#define RR_OFF_WEM_LOOT_NODES            0xB0u  /* Models.Models.WorldEntities.WorldEntitiesModel._lootNodes */
#define RR_OFF_WEM_HIDE_OBJECTS          0x1B0u /* Models.Models.WorldEntities.WorldEntitiesModel._hideObjects */
#define RR_OFF_CONTAINER_POS             0x28u  /* Models.Models.Container.ContainerModel.PositionModel */
#define RR_OFF_DOOR_STATE                0x30u  /* Models.Models.Door.DoorModel.State */
#define RR_OFF_DOOR_POS                  0x38u  /* Models.Models.Door.DoorModel.Position */
#define RR_OFF_DOOR_STATE_DATA           0x10u  /* Models.Models.DoorState.DoorStateModel._state */
#define RR_OFF_DROPPED_LOOT_POS          0x28u  /* Models.Models.LootModel.LootModel.InteractPositionModel */
#define RR_OFF_VEHICLE_LOOT_POS          0x28u  /* Models.Models.VehicleLootModel.VehicleLootModel.InteractPositionModel */
#define RR_OFF_POS_X                     0x10u  /* Models.Models.PositionModel.PositionModel.X */
#define RR_OFF_POS_Y                     0x14u  /* Models.Models.PositionModel.PositionModel.Y */
#define RR_OFF_POS_Z                     0x18u  /* Models.Models.PositionModel.PositionModel.Z */
#define RR_OFF_INTERACT_POS_X            0x10u  /* Models.Models.InteractPosition.InteractPositionModel.X */
#define RR_OFF_INTERACT_POS_Y            0x14u  /* Models.Models.InteractPosition.InteractPositionModel.Y */
#define RR_OFF_INTERACT_POS_Z            0x18u  /* Models.Models.InteractPosition.InteractPositionModel.Z */
#define RR_OFF_LOOK_MODEL                0x70u  /* Models.Models.BattleCharacter.BattleCharacterModel.LookDirection */
#define RR_OFF_CHAR_SKELETON             0x138u  /* Models.Models.BattleCharacter.BattleCharacterModel.SkeletonModel */
#define RR_OFF_CHAR_INVEH                0x1D0u  /* Models.Models.BattleCharacter.BattleCharacterModel.InVehicleModel */
#define RR_OFF_CHAR_STATE                0x1E8u  /* Models.Models.BattleCharacter.BattleCharacterModel.StateModel */
#define RR_OFF_COMMON_ITEM_IN_HANDS      0xB8u  /* Models.Data.BattleCharacterCommonData.ItemInHands */
#define RR_OFF_INVEH_ID                  0x10u  /* Models.Models.InVehicle.InVehicleModel._entityId */
#define RR_OFF_INVEH_TYPE                0x20u  /* Models.Models.InVehicle.InVehicleModel._vehicleType */
#define RR_OFF_STATE_HIDDEN              0x20u  /* Models.Models.BattleCharacterStateModel.BattleCharacterStateModel._characterHiddenStateModel */
#define RR_OFF_HIDDEN_ID_DATA            0x10u  /* Models.Models.CharacterHideObjectState.CharacterHideObjectStateModel._hideObjectEntityIdData */
#define RR_OFF_HIDE_DESC                 0x18u  /* Models.Models.HideObject.HideObjectModel.Description */
#define RR_OFF_HIDE_DESC_ID              0x20u  /* Models.References.HideObject.LocationHideObjectDescription.EntityId */
#define RR_OFF_HIDE_DESC_POS             0x30u  /* Models.References.HideObject.LocationHideObjectDescription.Position */
#define RR_OFF_HIDE_DESC_TYPE            0x28u  /* Models.References.HideObject.LocationHideObjectDescription.HideObjectDescriptionFunc */
#define RR_OFF_HIDE_OCCUPANT             0x10u  /* Models.Models.HideObject.HideObjectModel._entityId */
#define RR_OFF_HIDE_DESC_ROT             0x3Cu  /* Models.References.HideObject.LocationHideObjectDescription.Orientation */
#define RR_OFF_HIDE_DESC_INTERACT        0x4Cu  /* Models.References.HideObject.LocationHideObjectDescription.InteractPoint */
#define RR_OFF_BATTLE_VOICE_ROOM         0x630u  /* Game.Battle.BattleModel.VoiceChatBattleRoomModel */
#define RR_OFF_BATTLE_PLAYER_SLOTS       0x4D0u  /* Game.Battle.BattleModel.BattleCharacterSlotsModel */
#define RR_OFF_VOICE_ROOM_PARTICIPANTS   0x38u  /* Game.Global.VoiceChat.VoiceChatRoomModel.ParticipantsModel */
#define RR_OFF_VOICE_STRING_MAP          0x18u  /* Game.Global.VoiceChat.VoiceChatParticipantsModel._participantStringIdToModels */
#define RR_OFF_VOICE_SLOT                0x38u  /* Game.Battle.VoiceChat.VoiceChatBattleParticipantModel.SlotDescription */
#define RR_OFF_VOICE_HIDE_ID             0x64u  /* Game.Battle.VoiceChat.VoiceChatBattleParticipantModel.HideObjectEntityId */
#define RR_OFF_VOICE_USER_ID             0x18u  /* Game.Global.VoiceChat.VoiceChatRoomParticipantModel.ProductUserIdString */
#define RR_OFF_VOICE_SPEAKING            0x21u  /* Game.Global.VoiceChat.VoiceChatRoomParticipantModel.IsSpeaking */
#define RR_OFF_SLOTS_DICTIONARY          0x10u  /* Models.Models.BattleCharacterSlots.BattleCharacterSlotsModel._slots */
#define RR_OFF_SLOT_DATA                 0x10u  /* Models.Models.BattleCharacterSlots.BattleCharacterSlotModel._data (was _data_1) */
#define RR_OFF_SLOT_DESC                 0x18u  /* Models.Models.BattleCharacterSlots.BattleCharacterSlotModel.Description */
#define RR_OFF_SLOT_ENTITY_ID            0x20u  /* Models.Data.BattleCharacterSlotData.EntityId */
#define RR_OFF_SLOT_PUBLIC_ID            0x28u  /* Models.Data.BattleCharacterSlotData.PublicId */
#define RR_OFF_SLOT_NICKNAME             0x20u  /* Models.Models.BattleCharacterSlots.BattleCharacterSlotModel.<Nickname>k__BackingField (direct string) */
#define RR_OFF_SLOT_USER_ID              0x38u  /* Models.Data.BattleCharacterSlotData.EOSProductUserId */
#define RR_OFF_SEATS_DATA                0x10u  /* Models.Models.VehicleSeats.VehicleSeatsModel._data (was _data_1) */
#define RR_OFF_SEAT_OCCUPIED             0x20u  /* Models.Data.Vehicle.VehicleSeatData.Occupied */
#define RR_OFF_SEAT_ENTITY_ID            0x28u  /* Models.Data.Vehicle.VehicleSeatData.EntityId */
#define RR_OFF_CAR_ID                    0x10u  /* Models.Models.Car.CarModel.Id */
#define RR_OFF_CAR_OWNER_ROLE            0x48u  /* Models.Models.Car.CarModel.OwnerRole */
#define RR_OFF_CAR_DESC                  0x78u  /* Models.Models.Car.CarModel.Description */
#define RR_OFF_CAR_TRANSFORM             0xC0u  /* Models.Models.Car.CarModel.Transform */
#define RR_OFF_CAR_SEATS                 0xE0u  /* Models.Models.Car.CarModel.Seats */
#define RR_OFF_HELI_ID                   0x10u  /* Models.Models.Helicopter.HelicopterModel.Id */
#define RR_OFF_HELI_OWNER_ROLE           0xE8u  /* Models.Models.Helicopter.HelicopterModel.OwnerRole */
#define RR_OFF_HELI_DESC                 0x48u  /* Models.Models.Helicopter.HelicopterModel.Description */
#define RR_OFF_HELI_TRANSFORM            0x70u  /* Models.Models.Helicopter.HelicopterModel.Transform */
#define RR_OFF_HELI_SEATS                0x90u  /* Models.Models.Helicopter.HelicopterModel.Seats */
#define RR_OFF_ENTRY_GAME                0x28u  /* Start.UnityEntry._game */
#define RR_OFF_GAME_MODEL                0xD8u  /* Game.Game.<GameModel>k__BackingField */
#define RR_OFF_GAME_BATTLE               0x10u  /* Game.GameModel._battleModel */
#define RR_OFF_GAME_GLOBAL_MODEL         0x30u  /* Game.GameModel.<GlobalModel>k__BackingField */
#define RR_OFF_BATTLE_ROT_IN             0x40u  /* Game.Battle.BattleModel.PlayerRotationInput */
#define RR_OFF_BATTLE_MOVE_IN            0x48u  /* Game.Battle.BattleModel.PlayerMovementInput */
#define RR_OFF_BATTLE_INPUT              0x50u  /* Game.Battle.BattleModel.BattleInputModel */
#define RR_OFF_BATTLE_ENTITIES           0x90u  /* Game.Battle.BattleModel.BattleEntitiesModel */
#define RR_OFF_BATTLE_DATA_MODELS        0xA0u  /* Game.Battle.BattleModel.<DataModels>k__BackingField */
#define RR_OFF_BATTLE_AIM                0x198u /* Game.Battle.BattleModel.AimTargetModel */
#define RR_OFF_BATTLE_CAMERA             0x358u /* Game.Battle.BattleModel.BattleCameraModel */
#define RR_OFF_AIM_TARGET_CHAR_ID        0x10u  /* Game.Battle.AimTargetModel.<CharacterId>k__BackingField */
#define RR_OFF_AIM_TARGET_TYPE           0x14u  /* Game.Battle.AimTargetModel.<TargetType>k__BackingField */
#define RR_OFF_AIM_TARGET_OVERLAY_ID     0x18u  /* Game.Battle.AimTargetModel.<OverlayId>k__BackingField */
#define RR_OFF_BATTLE_ENTITIES_PHYSICS   0x10u  /* Game.Battle.BattleEntitiesModel._physicsSceneModel */
#define RR_OFF_PHYSICS_SCENE_DATA        0x10u  /* Models.Models.PhysicsScene.PhysicsSceneModel._data */
#define RR_OFF_BATTLE_WORLD              0x60u  /* Game.Battle.BattleEntitiesModel._worldEntitiesModel */
#define RR_OFF_BATTLE_MODELS             0x50u  /* Game.Battle.BattleEntitiesModel._models */
#define RR_OFF_BATTLE_SLOTS              0x80u  /* Game.Battle.BattleEntitiesModel._characterSlotModel */
#define RR_OFF_BATTLE_ENTITIES_GLOBAL    0xB0u  /* Game.Battle.BattleEntitiesModel._globalModel */
#define RR_OFF_BATTLE_LOCAL_PLAYER       0xD0u  /* Game.Battle.BattleEntitiesModel.<Player>k__BackingField */
#define RR_OFF_VIEWS_BATTLE              0x18u  /* Game.Battle.BattleEntitiesUpdater._battleEntitiesModel */
#define RR_OFF_VIEWS_ENTITY_UPDATERS     0x38u  /* Game.Battle.BattleEntitiesUpdater._entitiesViewsUpdaters */
#define RR_OFF_VIEWS_MODEL               0x70u  /* Game.Battle.BattleEntitiesUpdater._battleModel */
#define RR_OFF_VIEWS_GLOBAL              0x78u  /* Game.Battle.BattleEntitiesUpdater._globalModel */
#define RR_OFF_VIEWS_LOC_VM              0xE0u  /* Game.Battle.BattleEntitiesUpdater._locationScreenViewModel */
#define RR_OFF_VIEWS_CHARACTERS          0x110u /* Game.Battle.BattleEntitiesUpdater._characterEntityViews */
#define RR_OFF_VIEWS_CARS                0x118u /* Game.Battle.BattleEntitiesUpdater._carEntityViews */
#define RR_OFF_VIEWS_HELICOPTERS         0x120u /* Game.Battle.BattleEntitiesUpdater._helicopterEntityViews */
#define RR_OFF_PEVU_BSV                  0x68u  /* Game.Battle.EntityModel.Player.PlayerSexEntityViewUpdater._battleScreenView */
#define RR_OFF_PEVU_UPDATER              0xF0u  /* Game.Battle.EntityModel.Player.PlayerSexEntityViewUpdater._updater */
#define RR_OFF_SPRINT_SHAKE_MAX_FOV      0x58u  /* Game.Battle.EntityModel.Player.SprintCameraShakeUpdater._maxFov */
#define RR_OFF_SPRINT_SHAKE_MIN_FOV      0x5Cu  /* Game.Battle.EntityModel.Player.SprintCameraShakeUpdater._minFov */
#define RR_OFF_VCAM_LOOKAT               0xA8u  /* Cinemachine.CinemachineVirtualCamera.m_LookAt */
#define RR_OFF_VCAM_FOLLOW               0xB0u  /* Cinemachine.CinemachineVirtualCamera.m_Follow */
#define RR_OFF_VCAM_LENS                 0xB8u  /* Cinemachine.CinemachineVirtualCamera.m_Lens */
#define RR_OFF_BSV_ARMED_CAM             0xD0u  /* Game.Battle.BattleScreenView.<ArmedCharacterCamera>k__BackingField */
#define RR_OFF_BSV_SPRINT_CAM            0xF0u  /* Game.Battle.BattleScreenView.<SprintCamera>k__BackingField */
#define RR_OFF_BRAIN_CAM_STATE           0xB0u  /* Cinemachine.CinemachineBrain.<CurrentCameraState>k__BackingField */
#define RR_OFF_CAMSTATE_RAW_POS          0x4Cu  /* Cinemachine.CameraState.RawPosition (0xB0 + 0x4C = 0xFC) */
#define RR_OFF_ROT_IN_YAW                0x10u  /* PlayerRotationInputModel._yaw */
#define RR_OFF_ROT_IN_PITCH              0x14u  /* PlayerRotationInputModel._pitch */
#define RR_OFF_ROT_IN_ROLL               0x18u  /* PlayerRotationInputModel._roll */
#define RR_OFF_ROT_IN_QROT               0x1Cu  /* PlayerRotationInputModel.Rotation */
#define RR_OFF_ROT_IN_LOOK               0x2Cu  /* PlayerRotationInputModel.Look */
#define RR_OFF_BATTLE_IN_JUMP            0x60u  /* Game.Battle.BattleInputModel.IsJump */
#define RR_OFF_TIME_PERIOD               0x10u  /* ClientCore.Time.TimeModel.<ServerTickPeriod>k__BackingField */
#define RR_OFF_TIME_SIMULATED            0x60u  /* ClientCore.Time.TimeModel.<SimulatedNow>k__BackingField */
#define RR_OFF_TIME_PLAYER               0x68u  /* ClientCore.Time.TimeModel.<PlayerNow>k__BackingField */
#define RR_OFF_TIME_SERVER_TS            0x70u  /* ClientCore.Time.TimeModel.<LastServerUpdateTs>k__BackingField */
#define RR_OFF_AIM_BATTLE                0x30u  /* Game.Battle.Entities.Player.Updaters.BattleAimTargetUpdater._battleEntitiesModel */
#define RR_OFF_AIM_BRAIN                 0x48u  /* Game.Battle.Entities.Player.Updaters.BattleAimTargetUpdater._cinemachineBrain */
#define RR_OFF_GLOBAL_PARTY              0xC8u  /* Game.Global.GlobalModel.<PartyModel>k__BackingField */
#define RR_OFF_PARTY_SLOT_MEMBERS        0x28u  /* Game.Global.Party.PartyModel._partyMemberModels */
#define RR_OFF_PARTY_ACTUAL_MEMBERS      0x38u  /* Game.Global.Party.PartyModel._actualPartyMemberModels */
#define RR_OFF_PARTY_MEMBER_INFO         0x30u  /* Game.Global.Party.PartyMemberModel._characterInfo */
#define RR_OFF_PARTY_MEMBER_BATTLE_DATA  0x38u  /* Game.Global.Party.PartyMemberModel._battlePartyMemberData */
#define RR_OFF_PARTY_BATTLE_INFO_DATA    0x10u  /* Game.Global.Party.PartyMemberBattleDataModel._battlePartyMemberData */
#define RR_OFF_PARTY_DATA_ENTITY_ID      0x40u  /* Models.Data.Party.BattlePartyMemberData.<EntityId>k__BackingField */
#define RR_OFF_PARTY_DATA_HEALTH         0x50u  /* Models.Data.Party.BattlePartyMemberData.<Health>k__BackingField */
#define RR_OFF_PARTY_DATA_ARMOR          0x58u  /* Models.Data.Party.BattlePartyMemberData.<Armor>k__BackingField */
#define RR_OFF_PARTY_DATA_HIDE_ID        0x70u  /* Models.Data.Party.BattlePartyMemberData.<HideObjectEntityId>k__BackingField */
#define RR_OFF_DATA_MODELS_PARTY         0x50u  /* ClientCore.DataModels.<PlayerPartyDataModel>k__BackingField */
#define RR_OFF_DATA_MODEL_DATA           0x38u  /* ClientCore.DataModel.<Data>k__BackingField */
#define RR_OFF_PLAYER_PARTY_MEMBERS      0x30u  /* Models.Data.Party.PlayerPartyData.<Members>k__BackingField */
#define RR_OFF_REF_MAP_ITEMS             0x18u  /* Framework.Replication.Data.ReferenceMapData._items */
#define RR_OFF_CHAR_CONFIG_MAX_HEALTH    0x28u  /* Models.Models.BattleCharacter.BattleCharacterConfig.<MaxHealth>k__BackingField */
#define RR_OFF_PRIVATE_MODEL_HEALTH      0x1B0u /* Models.Models.BattleCharacterPrivate.BattleCharacterPrivateModel.<Health>k__BackingField */
#define RR_OFF_PRIVATE_MODEL_AIMING      0x1F0u /* Models.Models.BattleCharacterPrivate.BattleCharacterPrivateModel.<Aiming>k__BackingField */
#define RR_OFF_PBM_EVENT                 0x18u  /* Models.Models.BattleCharacterPrivate.BattleCharacterPrivateModel.<ShotEvent>k__BackingField */
#define RR_OFF_PUBLIC_NICKNAME           0x50u  /* Models.Data.BattleCharacterPublicData.Nickname */
#define RR_OFF_COMMON_ISDEAD             0xE0u  /* Models.Data.BattleCharacterCommonData.<IsDead>k__BackingField */

/* SkyController & SkySettings */
#define RR_OFF_LOCVM_SKYCTL              0x40u  /* Game.Battle.LocationScreenViewModel.<SkyController>k__BackingField */
#define RR_OFF_SKYCTL_SETTINGS           0x20u  /* SkyController.Settings */
#define RR_OFF_SKY_COLOR                 0x48u  /* SkySettings.SkyboxColor */
#define RR_OFF_SKY_LOWER                 0x58u  /* SkySettings.SkyboxLowerHemisphereColor */
#define RR_OFF_SUN_COLOR                 0x70u  /* SkySettings.SkyboxSunColor */
#define RR_OFF_SUN_SCALE                 0x80u  /* SkySettings.SkyboxSunScale */
#define RR_OFF_SUN_GLOW_SIZE             0x88u  /* SkySettings.SkyboxSunGlowSize */
#define RR_OFF_SUN_GLOW_INT              0x98u  /* SkySettings.SkyboxSunGlowIntensity */
#define RR_OFF_AMB_GROUND                0xB8u  /* SkySettings.AmbientGroundColor */
#define RR_OFF_AMB_EQUATOR               0xC8u  /* SkySettings.AmbientEquatorColor */
#define RR_OFF_AMB_SKY                   0xD8u  /* SkySettings.AmbientSkyColor */
#define RR_OFF_AMB_INT                   0x154u /* SkySettings.AmbientIntensity */
#define RR_OFF_FOG_ENABLE                0x240u /* SkySettings.EnableFog */
#define RR_OFF_FOG_COLOR                 0x258u /* SkySettings.FogColor */
#define RR_OFF_FOG_COLOR_OBJ             0x268u /* SkySettings.FogColorObjects */
#define RR_OFF_FOG_DENS1                 0x2CCu /* SkySettings.FogDensity1 */
#define RR_OFF_FOG_MAXOP1                0x2DCu /* SkySettings.FogMaxOpacity1 */
#define RR_OFF_FOG2_ENABLE               0x2E0u /* SkySettings.EnableSecondFogLayer */
#define RR_OFF_FAR_FOG_ENABLE            0x324u /* SkySettings.EnableFarFog */

/* Inventory Reveal / Instant Loot */
#define RR_OFF_GAME_VIEW_CONTAINER       0x10u  /* Game.Game._viewContainer */
#define RR_OFF_VC_BATTLE_SCREEN          0x30u  /* Start.ViewContainer._battleScreenContent */
#define RR_OFF_VC_BATTLE_SCREEN_ALT      0xD0u  /* Start.ViewContainer.<BattleScreenContent>k__BackingField */
#define RR_OFF_BSC_REVEAL_DESCRIPTIONS   0x540u /* Game.Battle.BattleScreenContent.<RevealViewDescriptions>k__BackingField */
#define RR_OFF_REVEAL_LIST               0x18u  /* Game.Battle.Inventory.Reveal.InventoryRevealViewDescriptions._list */
#define RR_OFF_REVEAL_DICT               0x20u  /* Game.Battle.Inventory.Reveal.InventoryRevealViewDescriptions._dictionary */
#define RR_OFF_REVEAL_TIME_TO_ONE_BORDER 0x58u  /* Game.Battle.Inventory.Reveal.InventoryRevealViewDescriptions.<TimeToOneCellBorder>k__BackingField */
#define RR_OFF_REVEAL_DESC_SHINE         0x18u  /* RevealViewDescription.<ShineSettings>k__BackingField */
#define RR_OFF_REVEAL_DESC_ICON          0x50u  /* RevealViewDescription.<IconRevealSettings>k__BackingField */
#define RR_OFF_ICON_REVEAL_DURATION      0x28u  /* Game.Global.Inventory.Reveal.Views.IconRevealFxSettings.Duration */
#define RR_OFF_SHINE_REVEAL_DURATION     0x60u  /* Game.Global.Inventory.Reveal.Views.RevealShineFxSettings.Duration */

/* Physics Body & Virtual Camera State */
#define RR_OFF_PLAYER_ENTITY_CLIENT      0x18u  /* Game.Battle.EntityModel.Player.PlayerEntityModel.<ClientModel>k__BackingField */
#define RR_OFF_PLAYER_ENTITY_SERVER      0x20u  /* Game.Battle.EntityModel.Player.PlayerEntityModel.<ServerModel>k__BackingField */
#define RR_OFF_CHAR_BODY_ID              0x50u  /* Models.Models.BattleCharacter.BattleCharacterModel.<BodyIdModel>k__BackingField */
#define RR_OFF_CHAR_VEL                  0xB8u  /* Models.Models.BattleCharacter.BattleCharacterModel.<Velocity>k__BackingField */
#define RR_OFF_CHAR_RB_ENABLED           0x1F0u /* Models.Models.BattleCharacter.BattleCharacterModel.<RigidBodyEnabled>k__BackingField */
#define RR_OFF_BODY_ID_VALUE             0x10u  /* Models.Models.Physics.BodyIdModel.<Value>k__BackingField (PhysicsBodyId) */
#define RR_OFF_VEL_VECTOR                0x10u  /* Models.Models.Velocity.CharacterVelocityModel.<Velocity>k__BackingField (Vector3) */
#define RR_OFF_PHYSICS_DYN_TYPE          0x50u  /* Models.Physics.PhysicsData.RuntimeDynamicBodyIdType */
#define RR_OFF_PHYSICS_DYN_BODIES        0x68u  /* Models.Physics.PhysicsData.RuntimeDynamicBodies */
#define RR_OFF_PHYSICS_LIST_NODES        0x10u  /* Models.Physics.PhysicsLinkedListData<T>.Nodes */
#define RR_OFF_RIGIDBODY_STRIDE          204u   /* sizeof(Models.Physics.RigidBodyData) */
#define RR_OFF_RB_ENABLED                0x4u  /* Models.Physics.RigidBodyData.Enabled */
#define RR_OFF_RB_POS                    0x30u  /* Models.Physics.RigidBodyData.Position */
#define RR_OFF_RB_LIN_VEL                0x74u  /* Models.Physics.RigidBodyData.LinearVelocity */
#define RR_OFF_RB_LIN_VEL_CORR           0x8Cu  /* Models.Physics.RigidBodyData.LinearVelocityCorrection */
#define RR_OFF_VCAM_STATE                0x108u /* Cinemachine.CinemachineVirtualCamera.m_State */

/* =========================================================================
 * Weapon spread, recoil and fire state
 *
 * All of the following are managed-object field offsets (not RVAs), read from
 * dumps/robrun_live_latest (dump.cs + script.json, dumped 2026-12-03). None of
 * them has been confirmed against a running build yet: every consumer checks
 * the owning class name before it reads, and gates its feature when the check
 * fails. Refresh with 2_src_port\update_offsets.bat after a game patch.
 * ========================================================================= */

/* BattleCharacterModel, shooting-side fields. */
#define RR_OFF_CHAR_FIRE                 0xC0u  /* BattleCharacterModel.FireModel */
#define RR_OFF_CHAR_WEAPON_RELOAD        0x158u /* BattleCharacterModel.WeaponReload (WeaponReloadModel) */
#define RR_OFF_CHAR_CUSTOMIZATION        0x238u /* BattleCharacterModel.CustomizationModel (ICustomizationModel) */
#define RR_OFF_CHAR_CUSTOM_VERSION       0x240u /* BattleCharacterModel.CustomizationVersionModel */

/* BattleCharacterPrivateModel, the local player's own shooting state. */
#define RR_OFF_PRIV_AIMING               0x1F0u /* BattleCharacterPrivateModel.Aiming (AimingModel) */
#define RR_OFF_PRIV_SPREAD_ARGS          0x220u /* BattleCharacterPrivateModel.WeaponSpreadArgsModel */
#define RR_OFF_PRIV_WEAPON_SPREAD        0x228u /* BattleCharacterPrivateModel.WeaponSpread (IPrimitiveModel<float>) */

/* Models.Models.WeaponSpreadArgs.WeaponSpreadArgsModel - the live per-shot
 * spread state. This is the one No Spread holds at zero; the weapon's
 * WeaponSpread description is shared reference data and is left alone. */
#define RR_OFF_SPREAD_HAS                0x10u  /* bool HasSpread */
#define RR_OFF_SPREAD_VALUE              0x14u  /* float Spread */
#define RR_OFF_SPREAD_STATE              0x18u  /* WeaponStateSpread StateSpread (pointer) */
#define RR_OFF_SPREAD_SHOT_OFF_X         0x20u  /* float ShotSpreadOffsetX */
#define RR_OFF_SPREAD_SHOT_OFF_Y         0x24u  /* float ShotSpreadOffsetY */
#define RR_OFF_SPREAD_BASIS_X            0x28u  /* Vector3 ShotSpreadBasisX */
#define RR_OFF_SPREAD_BASIS_Y            0x34u  /* Vector3 ShotSpreadBasisY */
#define RR_OFF_SPREAD_BASIS_Z            0x40u  /* Vector3 ShotSpreadBasisZ */

/* Models.References.Weapon.WeaponStateSpread / WeaponSpread.
 * Spread units are the game's own and are NOT known to be radians: the gates
 * built on them compare against Min/Max rather than converting to an angle. */
#define RR_OFF_STATE_SPREAD_MIN          0x10u  /* WeaponStateSpread.Min */
#define RR_OFF_STATE_SPREAD_MAX          0x14u  /* WeaponStateSpread.Max */
#define RR_OFF_WSPREAD_MOVING_STAND      0x10u  /* WeaponSpread.MovingStand */
#define RR_OFF_WSPREAD_MOVING_CROUCH     0x18u  /* WeaponSpread.MovingCrouch */
#define RR_OFF_WSPREAD_STILL_STAND       0x20u  /* WeaponSpread.StillStand */
#define RR_OFF_WSPREAD_STILL_CROUCH      0x28u  /* WeaponSpread.StillCrouch */
#define RR_OFF_WSPREAD_AIMED             0x30u  /* WeaponSpread.Aimed */
#define RR_OFF_WSPREAD_IN_AIR            0x38u  /* WeaponSpread.InAir */
#define RR_OFF_WSPREAD_SHOT_INC          0x40u  /* WeaponSpread.ShotInc (bloom per shot) */
#define RR_OFF_WSPREAD_TICK_DEC          0x44u  /* WeaponSpread.TickDec (decay per tick) */

/* Models.Models.Fire.FireModel and WeaponReloadModel. */
#define RR_OFF_FIRE_IS_FIRING            0x10u  /* IPrimitiveData<bool> _isFiring */
#define RR_OFF_FIRE_SHOT_END_TS          0x18u  /* IPrimitiveData<long> _shotEndTs */
#define RR_OFF_RELOAD_STATE              0x10u  /* IPrimitiveData<WeaponReloadStateDescription> _state */
#define RR_OFF_RELOAD_END_TS             0x18u  /* IPrimitiveData<long> _endTs */
#define RR_OFF_AIMING_VALUE              0x10u  /* AimingModel._aiming (IPrimitiveData<bool>) */

/* Game.Battle.EntityModel.Player.PlayerClientModel - client-side view state.
 * RecoilModel.RecoilOffset is a Vector2 the recoil updater drives from a fixed
 * per-weapon pattern. Whether it feeds the view rotation or only the crosshair
 * sprite is NOT established from the dump; see SpriteRecoilViewDescription. */
#define RR_OFF_CLIENT_RECOIL             0x2A8u /* PlayerClientModel.RecoilModel */
#define RR_OFF_CLIENT_FAKE_SPREAD        0x2B0u /* PlayerClientModel.FakeSpreadModel */
#define RR_OFF_RECOIL_OFFSET             0x10u  /* RecoilModel.RecoilOffset (Vector2) */
#define RR_OFF_FAKE_SPREAD_VALUE         0x10u  /* PlayerFakeSpreadModel.Spread */
#define RR_OFF_FAKE_SPREAD_AIR           0x14u  /* PlayerFakeSpreadModel.Air */
#define RR_OFF_FAKE_SPREAD_MOVE          0x18u  /* PlayerFakeSpreadModel.Move */

/* Game.Battle.Entities.Player.Recoil.SpriteRecoilViewDescription - the
 * per-weapon recoil pattern. Offsets is the shot-by-shot kick table, which is
 * what a feedforward compensator would read instead of differentiating the
 * camera. Unused so far: reaching it needs WeaponViewDescriptions, which this
 * tool does not resolve yet. */
#define RR_OFF_SPRITE_RECOIL_BOUND_Y     0x18u  /* float BoundY */
#define RR_OFF_SPRITE_RECOIL_THRESH_Y    0x1Cu  /* float ThresholdY */
#define RR_OFF_SPRITE_RECOIL_CUM_RAND    0x20u  /* float CumulativeRandomScale */
#define RR_OFF_SPRITE_RECOIL_BULLET_RAND 0x24u  /* float BulletRandomScale */
#define RR_OFF_SPRITE_RECOIL_DURATION    0x28u  /* float AttackDuration */
#define RR_OFF_SPRITE_RECOIL_DECAY_DELAY 0x2Cu  /* float DecayStartDelay */
#define RR_OFF_SPRITE_RECOIL_DECAY_SPEED 0x30u  /* float DecayEasingSpeed */
#define RR_OFF_SPRITE_RECOIL_OFFSETS     0x38u  /* List<Vector2> Offsets */

/* =========================================================================
 * Character customization (model changer)
 *
 * Same provenance and same caveat as the block above. The chain is
 *   BattleCharacterModel -> CustomizationModel -> CustomizationData
 * where every field is an IPrimitiveData<...Description> holding a pointer
 * into one of the reference tables below. Bumping CustomizationVersion is what
 * tells the view to rebuild; that it does so mid-battle is not yet verified.
 * ========================================================================= */
#define RR_OFF_CUSTOM_DATA               0x10u  /* CustomizationModel._customizationData */
#define RR_OFF_CUSTOM_VERSION_DATA       0x10u  /* CustomizationVersionModel._data (IPrimitiveData<int>) */

/* Models.Data.CustomizationData - male/neutral slots. */
#define RR_OFF_CD_SEX                    0x20u  /* IPrimitiveData<CharacterSexDescription> */
#define RR_OFF_CD_BEARD                  0x28u
#define RR_OFF_CD_BODY                   0x30u  /* CharacterBodyDescription - the model slot */
#define RR_OFF_CD_HAIR                   0x38u
#define RR_OFF_CD_HEAD                   0x40u
#define RR_OFF_CD_HAIR_COLOR             0x48u
#define RR_OFF_CD_SKIN_COLOR             0x70u
#define RR_OFF_CD_BAG                    0x78u
#define RR_OFF_CD_MASK                   0x80u
#define RR_OFF_CD_EYE_COLOR              0x88u
#define RR_OFF_CD_MARK                   0x90u
#define RR_OFF_CD_KEYCHAIN               0x98u
#define RR_OFF_CD_TATTOO                 0xA0u
#define RR_OFF_CD_TATTOO_GRADE           0xA8u  /* IPrimitiveData<int> */
/* Female slots. The game picks the F* set when Sex says female, so a model
 * change has to write the matching set or nothing visible happens. */
#define RR_OFF_CD_FBODY                  0xB0u
#define RR_OFF_CD_FHAIR                  0xB8u
#define RR_OFF_CD_FHEAD                  0xC0u
#define RR_OFF_CD_FSKIN_COLOR            0xE0u
#define RR_OFF_CD_FBAG                   0xE8u
#define RR_OFF_CD_FMASK                  0xF0u
#define RR_OFF_CD_FEYE_COLOR             0xF8u
#define RR_OFF_CD_FMARK                  0x118u
#define RR_OFF_CD_FKEYCHAIN              0x120u
#define RR_OFF_CD_SHOW_MASK              0x138u /* IPrimitiveData<bool> IsShowMaskEnabled */

/* Models.Models.References - the reference tables, reached through the static
 * GameModels.References. Each is a ReadOnlyEnum<T>: _items is the List<T> of
 * every entry in the build, _idsCache maps the string id to the entry.
 * Entry names live at the common description Name field (RR_OFF_DESC_NAME). */
#define RR_OFF_GAMEMODELS_REFERENCES     0x00u  /* static GameModels.References, static-field block */
#define RR_OFF_REFS_CHAR_BAGS            0x2E8u
#define RR_OFF_REFS_CHAR_BEARDS          0x2F0u
#define RR_OFF_REFS_CHAR_BODIES          0x2F8u
#define RR_OFF_REFS_CHAR_EYE_COLORS      0x300u
#define RR_OFF_REFS_CHAR_FBODIES         0x308u
#define RR_OFF_REFS_CHAR_FHAIRS          0x310u
#define RR_OFF_REFS_CHAR_FHEADS          0x318u
#define RR_OFF_REFS_CHAR_HAIRS           0x348u
#define RR_OFF_REFS_CHAR_HEADS           0x350u
#define RR_OFF_REFS_CHAR_KEYCHAINS       0x368u
#define RR_OFF_REFS_CHAR_MARKS           0x370u
#define RR_OFF_REFS_CHAR_MASKS           0x378u
#define RR_OFF_REFS_CHAR_SKIN_COLORS     0x380u
#define RR_OFF_RO_ENUM_ITEMS             0x10u  /* ReadOnlyEnum<T>._items (List<T>) */
#define RR_OFF_RO_ENUM_IDS               0x18u  /* ReadOnlyEnum<T>._idsCache (Dictionary<string,T>) */
/* Customizer description bodies, past the common description header. */
#define RR_OFF_CUST_DESC_AVAILABLE       0x20u  /* CharacterBodyDescription.IsAvailable */
#define RR_OFF_CUST_DESC_PRICE           0x24u  /* .CryptoCoinsPrice */
#define RR_OFF_CUST_DESC_HIDDEN          0x30u  /* .IsHidden */

/* LookDirectionModel, the shot-direction source.
 * ShotArgsSystem.Tick takes LookDirectionModel together with the camera
 * position, runs GetShotDirection / ApplySpreadToShotDirection on it and fills
 * ShotArgsModel; PredictShotSystem then consumes ShotArgsModel. Neither camera
 * model is in that chain, so a direction written here moves the bullet without
 * moving the view. Reached from BattleCharacterModel + RR_OFF_LOOK_MODEL.
 * [dump 2026-12-07 robrun_live_latest | TypeDefIndex 3802 | managed field
 *  offsets, non-generic class, 0x10 object header | _value 0x10 and _yaw 0x1C
 *  confirmed in GameAssembly.dll 2026-12-04: get_Value reads 12 bytes from
 *  [rdx+0x10], get_Yaw/set_Yaw read and write [rcx+0x1C] | not verified live] */
#define RR_OFF_LOOK_VALUE                0x10u  /* LookDirectionModel._value (Vector3) */
#define RR_OFF_LOOK_YAW                  0x1Cu  /* LookDirectionModel._yaw   (float)   */
#define RR_OFF_LOOK_PITCH                0x20u  /* LookDirectionModel._pitch (float)   */

#endif /* ROBRUN_SDK_OFFSETS_H */
