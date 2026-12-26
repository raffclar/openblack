/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

namespace openblack::pack_numbers
{
struct PackNumbers;
} // namespace openblack::pack_numbers

namespace openblack::chlapi
{

// The script natives. The table in CHLApi.cpp binds each of them to its number.

// In CHLApi.cpp
void None();

// In CHLApi/CameraNatives.cpp: camera and view
void SetCameraPosition();
void SetCameraFocus();
void MoveCameraPosition();
void MoveCameraFocus();
void GetCameraPosition();
void GetCameraFocus();
void GameThingFieldOfView();
void PosFieldOfView();
void StartCameraControl();
void EndCameraControl();
void SetWidescreen();
void SetFocus();
void SetFocusIsle();
void HasCameraArrived();
void FocusFollow();
void PositionFollow();
void ConvertCameraPosition();
void ConvertCameraFocus();
void StartDualCamera();
void UpdateDualCamera();
void ReleaseDualCamera();
void CreateDualCameraWithPoint();
void SetCameraToFaceObject();
void MoveCameraToFaceObject();
void RunCameraPath();
void WidescreenTransistionFinished();
void SetCameraZone();
void FocusAndPositionFollow();
void CameraProperties();
void ShakeCamera();
void SetFixedCamRotation();
void SetFade();
void SetFadeIn();
void FadeFinished();
void SetFocusFollow();
void SetPositionFollow();
void SetFocusAndPositionFollow();
void SetCameraLens();
void MoveCameraLens();
void StoreCameraDetails();
void RestoreCameraDetails();
void SetCameraPosFocLens();
void MoveCameraPosFocLens();
void SetGraphicsClipping();
void SetFocusOnObject();
void ReleaseObjectFocus();
void GetStoredCameraPosition();
void GetStoredCameraFocus();
void GameThingCanViewCamera();
void SetFocusFollowComputerPlayer();
void SetPositionFollowComputerPlayer();
void GetFacingCameraPosition();
void SetClippingWindow();
void ClearClippingWindow();

// In CHLApi/HelpNatives.cpp: advisors, help, dialogue and text
void SpiritEject();
void SpiritHome();
void SpiritPointPos();
void SpiritPointGameThing();
void RunText();
void TempText();
void TextRead();
void GetActionTextForObject();
void StartDialogue();
void EndDialogue();
void IsDialogueReady();
void PlaySpiritAnim();
void PlaySpiritAnimInWorld();
void SpiritPlayed();
void ClingSpirit();
void FlySpirit();
void HelpSystemOn();
void TempTextWithNumber();
void RunTextWithNumber();
void SpiritSpeaks();
void GetHelp();
void SetHelpSystem();
void SpiritAppear();
void SpiritDisappear();
void GetFirstHelp();
void GetLastHelp();
void GameClearDialogue();
void GameCloseDialogue();
void SpiritScreenPoint();
void GameDrawText();
void GameDrawTempText();
void FadeAllDrawText();
void SetDrawTextColour();

// In CHLApi/SoundNatives.cpp: sound and music
void PlaySoundEffect();
void StartMusic();
void StopMusic();
void AttachMusic();
void DetachMusic();
void MoveMusic();
void EnableDisableMusic();
void GetMusicObjDistance();
void GetMusicEnumDistance();
void SetMusicPlayPosition();
void RestartMusic();
void MusicPlayed191();
void StartAngleSound285();
void SetCreatureSound();
void LastMusicLine();
void GamePlaySaySoundEffect();
void StartAngleSound348();
void MusicPlayed350();
void SetGameSound();
void SoundExists();
void StopSoundEffect();
void EnableDisableAlignmentMusic();
void AttachSoundTag();
void DetachSoundTag();
void GameSoundPlaying();
void SaySoundEffectPlaying();

// In CHLApi/CreatureNatives.cpp: creatures
void OverrideStateAnimation(const pack_numbers::PackNumbers& numbers);
void CreatureCreateRelativeToCreature();
void CreatureLearnEverything();
void CreatureSetKnowsAction();
void CreatureSetAgendaPriority();
void CreatureTurnOffAllDesires();
void CreatureLearnDistinctionAboutActivityObject();
void CreatureDoAction();
void InCreatureHand();
void CreatureSetDesireValue();
void CreatureSetDesireActivated78();
void CreatureSetDesireActivated79();
void CreatureSetDesireMaximum();
void CreatureSetPlayer();
void CreatureInitialiseNumTimesPerformedAction();
void CreatureGetNumTimesActionPerformed();
void SetCreatureHelp();
void CreatureDesireIs();
void CreatureForceFinish();
void AttachObjectLeashToObject();
void AttachObjectLeashToHand();
void DetachObjectLeash();
void SetCreatureOnlyDesire();
void SetCreatureOnlyDesireOff();
void CallPlayerCreature();
void SetCreatureDevStage();
void SwapCreature();
void IsLeashed();
void SetCreatureHome();
void IsFighting();
void CreatureSpellReversion();
void GetDesire();
void SetLeashWorks();
void LoadMyCreature();
void CreatureLearnEverythingExcluding();
void GetArsePosition();
void IsLeashedToObject();
void IsCreatureAvailable();
void GetActionCount();
void GetObjectLeashType();
void CreatureReaction();
void CreatureInDevScript();
void SetDrawLeash();
void CreatureForceFriends();
void CreatureInteractingWith();
void LoadCreature();
void OpposingCreature();
void GetBellyPosition();
void SetCreatureCreedProperties();
void SetCreatureName();
void ClearActorMind();
void ToggleLeash();
void SetCreatureAutoFighting();
void IsAutoFighting();
void SetCreatureQueueFightMove();
void SetCreatureQueueFightSpell();
void SetCreatureQueueFightStep();
void GetCreatureFightAction();
void CreatureFightQueueHits();
void SetFightExit();
void SetCreatureInTemple();
void PosValidForCreature();
void CreatureAutoscale();

// In CHLApi/FlockNatives.cpp: flocks, dances and containers
void FlockCreate();
void FlockAttach();
void FlockDetach();
void FlockDisband();
void IdSize();
void FlockMember();
void DanceCreate();
void PopulateContainer();
void GetObjectFlock();
void FlockWithinLimits();
void IdAdultSize();
void ObjectCapacity();
void ObjectAdultCapacity();
void GetFirstInContainer();
void GetNextInContainer();

// In CHLApi/EffectNatives.cpp: effects, magic, weather and fire
void SpecialEffectPosition();
void SpecialEffectObject();
void ChangeInnerOuterProperties();
void ChangeWeatherProperties();
void ChangeLightningProperties();
void ChangeTimeFadeProperties();
void ChangeCloudProperties();
void IdPoisonedSize();
void IsPoisoned();
void CallPoisonedIn();
void CallNotPoisonedIn();
void IsOnFire();
void IsFireNear();
void SetPoisoned();
void SetTemperature();
void SetOnFire();
void SpellAtThing();
void SpellAtPos();
void SpellAtPoint();
void SetMagicRadius();
void SetPlayerMagic();
void HasPlayerMagic();
void VortexFadeOut();
void ObjectCastByObject();
void IsWindMagicAtPos();
void CreateMist();
void SetMistFade();
void SetObjectColour();
void EffectFromFile();
void AlexSpecialEffectPosition();
void PlayerSpellCastTime();
void PlayerSpellLastCast();
void GetLastSpellCastPos();
void AddSpotVisualTargetPos();
void AddSpotVisualTargetObject();
void SetSunDraw();
void SetHurtByFire();
void VortexParameters();
void IsSpellCharging();
void IsThatSpellCharging();
void GameSetMana();
void SetMagicProperties();
void IsAffectedBySpell();
void SetMagicInObject();
void SetPlayerWindResistance();
void GetPlayerWindResistance();
void PauseUnpauseClimateSystem();
void PauseUnpauseStormCreationInClimateSystem();
void GetManaForSpell();
void KillStormsInArea();
void GetMana();
void ClearPlayerSpellCharging();
void SetSetOnFire();
void GetSpellIconInTemple();

// In CHLApi/PlayerNatives.cpp: players, towns and computer players
void GetAlignment();
void SetAlignment();
void InfluenceObject();
void InfluencePosition();
void GetInfluence();
void BuildBuilding();
void GetResource();
void AddResource();
void RemoveResource();
void GetNearestTownOfPlayer();
void SetAttackOwnTown();
void BeliefForPlayer();
void ObjectRelativeBelief();
void SetVirtualInfluence();
void MoveComputerPlayerPosition();
void EnableDisableComputerPlayer311();
void GetComputerPlayerPosition();
void SetComputerPlayerPosition();
void SetPlayerBelief();
void SetTownDesireBoost();
void ComputerPlayerReady();
void EnableDisableComputerPlayer345();
void SetComputerPlayerPersonality();
void SetComputerPlayerSuppression();
void ForceComputerPlayerAction();
void QueueComputerPlayerAction();
void GetTownWithId();
void SetDisciple();
void ReleaseComputerPlayer();
void SetComputerPlayerSpeed();
void CallComputerPlayer();
void CallBuildingInTown();
void SetCanBuildWorshipsite();
void SetComputerPlayerAttitude();
void GetComputerPlayerAttitude();
void LoadComputerPlayerPersonality();
void SaveComputerPlayerPersonality();
void SetPlayerAlly();
void GetPlayerAlly();
void GetTownWorshipDeaths();
void GetPlayerTownTotal();
void GetTotemStatue();
void SetLandBalance();
void SetObjectBeliefScale();
void GetTownAndVillagerHealthTotal();
void GameAddForBuilding();
void GetSacrificeTotal();
void GetTemplePosition();
void GameClearComputerPlayerActions();
void GetTempleEntrancePosition();

// In CHLApi/ChallengeNatives.cpp: challenges, rewards and highlights
void Snapshot();
void UpdateSnapshot();
void CreateReward();
void CreateRewardInTown();
void CreateHighlight();
void SetDrawHighlight();
void HighlightProperties();
void UpdateSnapshotPicture();

// In CHLApi/HandNatives.cpp: the hand and input
void GetHandPosition();
void ClearClickedObject();
void ClearClickedPosition();
void PositionClicked();
void GetObjectHandIsOver();
void PlayGesture();
void HasMouseWheel();
void NumMouseButtons();
void PlayHandDemo();
void IsPlayingHandDemo();
void HandDemoTrigger();
void GetHandState();
void KeyDown();
void GetObjectClicked();
void SetHandDemoKeys();

// In CHLApi/GameNatives.cpp: game flow, time, timers, land and games
void Random();
void DllGettime();
void SetInterfaceInteraction();
void Played();
void RandomUlong();
void SetGamespeed();
void StartCountdownTimer();
void RemoveCountdownTimer();
void GetCountdownTimer();
void CountdownTimerExists();
void HideCountdownTimer();
void GetMoonPercentage();
void SetGameTime();
void GetGameTime();
void GetRealTime();
void GetRealDay115();
void GetRealDay116();
void GetRealMonth();
void GetRealYear();
void StartGameSpeed();
void EndGameSpeed();
void RevealCountdownTimer();
void SetTimerTime();
void CreateTimer();
void GetTimerTimeRemaining();
void GetTimerTimeSinceSet();
void GetLandHeight();
void LoadMap();
void StopAllScriptsExcluding();
void StopAllScriptsInFilesExcluding();
void StopScript();
void StopScriptsInFiles();
void SetAnimationModify();
void SetAviSequence();
void DevFunction();
void GetArena();
void GetFootballPitch();
void StopAllGames();
void AttachToGame();
void DetachFromGame();
void DetachUndefinedFromGame();
void SetOnlyForScripts();
void StartMatchWithReferee();
void GameTeamSize();
void GameType();
void GameSubType();
void GetEventsPerSecond();
void GetTimeSince();
void GetTotalEvents();
void PlayedPercentage();
void GetInteractionMagnitude();
void GameTimeOnOff();
void MoveGameTime();
void SetHighGraphicsDetail();
void ImmersionExists();
void IsLockedInteraction();
void EnterExitCitadel();
void StopScriptsInFilesExcluding();
void SetBookmarkPosition();
void SetScaffoldProperties();
void InsideTemple();
void SetGameTimeProperties();
void ResetGameTimeProperties();
void SetInterfaceCitadel();
void MapScriptFunction();
void WithinRotation();
void StartImmersion();
void StopImmersion();
void StopAllImmersion();
void SaveGameInSlot();
void CanSkipTutorial();
void CanSkipCreatureTraining();
void IsKeepingOldCreature();
void CurrentProfileHasCreature();

// In CHLApi/PropertyNatives.cpp: the state, properties and places of objects
void SetScriptState();
void SetScriptStatePos();
void SetScriptFloat();
void SetScriptUlong();
void GetProperty();
void SetProperty();
void GetPosition();
void SetPosition();
void SetPositionIsle();
void GetDistance();

// In CHLApi/ObjectNatives.cpp: objects: their state, properties, places and searches
void GameThingClicked();
void Call();
void Create();
void MoveGameThing();
void ObjectDelete();
void CallNear();
void CallIn();
void CallInNear();
void GetObjectDropped();
void ClearDroppedByObject();
void CreateReaction();
void RemoveReaction();
void GetTargetObject();
void LookGameThing();
void GetObjectDestination();
void AddReference();
void RemoveReference();
void SetHeadingAndSpeed();
void SetHeadingSpeedAndSpin();
void SetAffectedByWind();
void GetTargetRelativePos();
void StopPointing();
void StopLooking();
void LookAtPosition();
void CallInNotNear();
void GetObjectState();
void GetInclusionDistance();
void ReleaseFromScript();
void SetIdMoveable();
void SetIdPickupable();
void SetTarget();
void WalkPath();
void GetWalkPathPercentage();
void IsOfType();
void ClearHitObject();
void GameThingHit();
void GetSlowestSpeed();
void GetObjectHeld199();
void GetHitObject();
void GetObjectWhichHit();
void GetLastObjectWhichHitLand();
void ClearHitLandObject();
void CreateWithAngleAndScale();
void SetActive();
void SetActiveOfIsle();
void ThingValid();
void RemoveReactionOfType();
void GetObjectFade();
void GetObjectHeld273();
void SetSkeleton();
void IsSkeleton();
void SetIndestructable();
void SetOpenClose();
void SetIntroBuilding();
void CallNearInState();
void ObjectInfoBits();
void ConfinedObject();
void ClearConfinedObject();
void PlayJcSpecial();
void IsPlayingJcSpecial();
void ThingJcSpecial();
void CreateRandomVillagerOfTribe();
void SexIsMale();
void IsActive();
void CallFlying();
void SetObjectFadeIn();
void SquareRoot();
void RestartObject();
void SetObjectCarrying();
void GetTimeSinceObjectAttacked();
void GetDeadLiving();

// The new natives of Creature Isle, by their numbers in Creature Isle
void CreatureHelpOn();
void CreatureSetPlayerOfIsle();
void CreatureSetKnowsActionOfIsle();
void CreatureCreateRelativeToCreatureOfIsle();
void GetCreatureKnowsAction();
void GetCreatureCurrentAction();
void GetCreatureSpellSkill();
void SetObjectLightbulb();
void DoActionAtPos();
void MouseDown();
void GetMouseAcross();
void GetMouseDown();
void SetDolphinMove();
void FireGun();
void GunAnglePitch();
void StartCannonCamera();
void EndCannonCamera();
void SetCannonStrength();
void GetLandingPos();
void SetCameraHeadingFollow();
void SpellAtThingOfIsle();
void SpellAtPosOfIsle();
void SetPlayerMagicOfIsle();
void HasPlayerMagicOfIsle();
// In CHLApi/EffectNatives.cpp. The Creature Isle form also gives a dispenser the two miracles of Creature Isle.
void SetMagicPropertiesOfIsle();
void SetCreatureDistanceFromHome();
void SetCreatureMaster();
void CreatureCreateYoungWithKnowledge();
void SetCreatureFollowMaster();
void CreatureCanLearn();
// In CHLApi/CreatureNatives.cpp. A script tells a creature to reach only with its right hand.
void CreatureSetRightHandOnly();
void SetObjectTattoo();
// In CHLApi/ObjectNatives.cpp. A script stops or allows the leash on a thing.
void CanBeLeashed();
// In CHLApi/ObjectNatives.cpp. A script makes a creature immune to miracles, or asks if a thing is immune.
void EnableObjectImmuneToSpells();
void IsObjectImmuneToSpells();
// In CHLApi/ObjectNatives.cpp. In Creature Isle, a script gets the world position of a point of the model of a thing.
void GetObjectEp();
void SetBookmarkOnObject();
// In CHLApi/ObjectNatives.cpp. In Creature Isle, a script turns the navigation of a creature off or on.
void SetObjectNavigation();
// In CHLApi/ObjectNatives.cpp. The Creature Isle form of THING_JC_SPECIAL, which can raise a plinth of the Dojo.
void ThingJcSpecialOfIsle();
// In CHLApi/ObjectNatives.cpp. The Creature Isle form of PLAY_JC_SPECIAL, which adds the boat films of the missionaries.
void PlayJcSpecialOfIsle();
// In CHLApi/ObjectNatives.cpp. A script ends the miracles on a creature.
void ClearSpellsOnObject();
// In CHLApi/EffectNatives.cpp. A script removes the fires in a circle.
void SetOnFireOfIsle();
void PlayedOfIsle();
void GameDeleteFire();
// In CHLApi/EffectNatives.cpp. A script removes the pieces broken off buildings in a sphere.
void DeleteFragmentsInRadius();
// In CHLApi/CreatureNatives.cpp. A script asks for the thing that the leash of a player is tied to.
void GetObjectObjectLeashedTo();
// In CHLApi/CameraNatives.cpp. In Creature Isle, the camera commands also move the camera under another view.
void SaveGameInSlotOfIsle();
void SetCameraPositionOfIsle();
void SetCameraFocusOfIsle();
void MoveCameraPositionOfIsle();
void MoveCameraFocusOfIsle();
// In CHLApi/CreatureNatives.cpp. The fights of Creature Isle: the queue, the lock, the queued moves only, the exit.
void SetCreatureQueueFightMoveOfIsle();
void SetCreatureQueueFightSpellOfIsle();
void SetCreatureQueueFightStepOfIsle();
void CreatureClearFightQueue();
void SetFightLock();
void SetFightQueueOnly();
void SetFightCameraExit();
// In CHLApi/CreatureNatives.cpp. In Creature Isle, a script stops a creature from dropping what it holds.
void SetCreatureCanDrop();
// In CHLApi/GameNatives.cpp. The trial clock of Creature Isle: start, stop, place on the screen and time.
void StartCountdownTimerOfIsle();
void EndCountdownTimer();
void SetCountdownTimerDraw();
void GetCountdownTimerTime();
// In CHLApi/CameraNatives.cpp. A script holds the cinema bars in with no task.
void GameHoldWidescreen();
// In CHLApi/CameraNatives.cpp. In Creature Isle, a script asks whether the cinema bars of a task show.
void InWidescreen();
void SetWidescreenOfIsle();
void SetDrawScoreboard();
void SetVillagerSound();
// In CHLApi/HelpNatives.cpp. A script stops the speech of the advisors.
void StopDialogueSound();
// In CHLApi/HelpNatives.cpp. In Creature Isle, RUN_TEXT also gives the speaker of the text.
void RunTextOfIsle();
// In CHLApi/ChallengeNatives.cpp. A script gives a score board its number.
void SetObjectScore();
void SetDieRollCheck();
// In CHLApi/ChallengeNatives.cpp. The Creature Isle form of CREATE_HIGHLIGHT: the challenge comes first.
void CreateHighlightOfIsle();
void SnapshotOfIsle();
void UpdateSnapshotOfIsle();
void UpdateSnapshotPictureOfIsle();
// In CHLApi/ChallengeNatives.cpp. A script reads the number of a score board.
void GetObjectScore();
// In CHLApi/PlayerNatives.cpp. A script makes a town.
void GameCreateTown();
// In CHLApi/PlayerNatives.cpp. A script makes the temple of a player.
void CreatePlayerTemple();
// In CHLApi/PlayerNatives.cpp. The wood pile of the site at an abode.
void CallBuildingWoodpileInTown();
// In CHLApi/PropertyNatives.cpp. The numbers of the packs of Creature Isle give the animation of a villager.
void ThingPlayAnim(const pack_numbers::PackNumbers& numbers);

} // namespace openblack::chlapi
