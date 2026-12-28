/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include "3D/TempleScreenInterface.h"
#include "BoxButtonsHeld.h"
#include "Canvas.h"
#include "ChatControls.h"
#include "Creature/CreatureFightHud.h"
#include "Creature/CreatureStatusPanel.h"
#include "Creature/CreatureTattoo.h"
#include "CustomMusicControls.h"
#include "DialogPainter.h"
#include "EndGameBox.h"
#include "GameFont.h"
#include "GameMenu.h"
#include "Graphics/WorldLabelGroup.h"
#include "Hand/HandTricons.h"
#include "Help/ControlIcons.h"
#include "Help/SingAlong.h"
#include "HelpPageBox.h"
#include "IncomingMessageStrip.h"
#include "Input/BoxKeyboard.h"
#include "Input/TypedQueue.h"
#include "LandInfoBox.h"
#include "LogoEffect.h"
#include "MenuBackdrop.h"
#include "MultiplayerBoxes.h"
#include "NewPlayerBox.h"
#include "SaveGameBoxes.h"
#include "ScreenFade.h"
#include "SkipBox.h"
#include "SkirmishBox.h"
#include "StaffQuestionBox.h"
#include "Story/PlaygroundTrip.h"
#include "StoryHistoryBox.h"
#include "TattooEditorDialog.h"
#include "TextDatabase.h"
#include "ToolTips.h"
#include "VillagerLabels.h"

union SDL_Event;

namespace openblack::graphics
{
class Texture2D;
class VideoOverlay;
} // namespace openblack::graphics

namespace openblack::help
{
class DialogueText;
enum class TextFont : uint8_t;
struct TextFrame;
struct TextRegion;
namespace tip_bubble
{
struct ControlIcon;
struct Line;
} // namespace tip_bubble
struct TextRun;
} // namespace openblack::help

namespace openblack::input
{
struct KeyBinding;
} // namespace openblack::input

namespace openblack::gui
{

/// The game's own interface, drawn over the scene: the menu that Escape brings up and the start-of-game question.
///
/// It loads what Black & White's dialogs are made of: the texts of the info scripts, the font j0 and the front end
/// atlas, and takes the mouse and keyboard from the game while a dialog is open. It is the screen that the temple uses.
class GameInterface final: public TempleScreenInterface
{
public:
	/// Null when the game's files for it are missing. The player's own pictures take the places of their symbols.
	static std::unique_ptr<GameInterface> Create(std::u16string_view playerName, MenuSettings settings,
	                                             const creature_tattoo::Pictures& pictures);
	/// The texts of the game from its text scripts, which the interface and the help's dialogue show
	[[nodiscard]] static TextDatabase LoadTexts();
	~GameInterface() override;

	/// Takes every key press and mouse event while the menu or a dialog is open. True when the event was taken.
	bool ProcessEvent(const SDL_Event& event, glm::u16vec2 resolution);
	/// The text box that has the keyboard takes one character of the typed queue. Call this once in each frame.
	void TakeTypedCharacter();
	/// The typed queue becomes empty, as the game does when it resets the input: before the first frame of a game and
	/// after a save
	void ClearTypedQueue() noexcept;
	/// The Talk key acts: the typed queue becomes empty, then the chat line opens. The line closes after it sends.
	void Talk();
	/// The game's menu opens, as Escape in play opens it
	void OpenMenu();
	/// Makes the symbols' picture again, with the player's own pictures in the places of their symbols
	void SetSymbolPictures(const creature_tattoo::Pictures& pictures);
	/// What the player last chose in the menu, once
	GameMenu::Action TakeAction();
	/// A developer tool chooses an action as the menu chooses it, such as the start of a new game. The game takes it in
	/// this frame, as it takes a choice of the menu.
	void ChooseMenuAction(GameMenu::Action action) { TakeMenuAction(action); }
	/// Whether the menu's settings changed since last asked
	bool TakeSettingsChanged() { return _menu->TakeSettingsChanged(); }

	void Update(float deltaSeconds);
	/// The open dialogs and, over them, the pointer at the mouse. The pointer also shows over the debug windows, which
	/// hide the hand, and is drawn over them.
	void Draw(glm::u16vec2 resolution, glm::ivec2 mouse, uint32_t milliseconds, bool overDebugWindow);
	/// Submits a group of the labels in the world that the last Draw drew, at its point in the scene. A group submits
	/// one time in a frame.
	void SubmitWorldLabels(graphics::WorldLabelGroup group);
	/// Submits the words of the learning marks that the last Draw drew, up to and with a mark by its place in the order
	/// that the game draws the marks in. The words of each mark submit one time. SubmitWorldLabels submits the rest.
	void SubmitLearningWords(uint32_t throughMark);
	/// Submits each group of the labels in the world that the scene did not submit, in the order of the groups
	void SubmitWaitingWorldLabels();
	/// The box that shows while the game saves or loads, drawn alone as a frame of its own over the last picture
	void DrawSavingBox(glm::u16vec2 resolution, bool loading, bool darken);

	[[nodiscard]] GameMenu& GetMenu() noexcept { return *_menu; }
	/// Whether the advisors' words were drawn at the last frame drawn, which the gestures' hints fade out for
	[[nodiscard]] bool WereDialogueWordsDrawn() const noexcept { return _dialogueWordsDrawn; }

	/// Asks the player how to start the new game, offering to keep the old creature only when the current profile has
	/// one. The box takes the mouse and every key until answered.
	void ShowSkipBox(bool currentProfileHasCreature);
	/// The answer to the start-of-game question, once
	std::optional<new_game_choice::Choice> TakeSkipBoxAnswer() { return std::exchange(_skipBoxAnswer, std::nullopt); }
	/// Closes the start-of-game question with no answer. Returns true when the question was open.
	bool WithdrawSkipBox()
	{
		_skipBoxAnswer.reset();
		return _skipBox->Withdraw();
	}
	/// The start-of-game question's box, up or not
	[[nodiscard]] const SkipBox& GetSkipBox() const noexcept { return *_skipBox; }
	/// The controls of the custom music player at the top right of the screen
	[[nodiscard]] CustomMusicControls& GetMusicControls() noexcept { return *_musicControls; }
	[[nodiscard]] const CustomMusicControls& GetMusicControls() const noexcept { return *_musicControls; }
	/// The incoming message at the bottom left of the screen
	[[nodiscard]] const IncomingMessageStrip& GetIncomingMessages() const noexcept { return *_incomingMessages; }
	/// The chat of a network game at the top right of the screen
	[[nodiscard]] ChatControls& GetChatControls() noexcept { return *_chatControls; }
	[[nodiscard]] const ChatControls& GetChatControls() const noexcept { return *_chatControls; }
	/// The keys go to the line of the chat
	[[nodiscard]] bool ChatWantsKeys() const;
	/// The boxes on the screen that can take the keyboard, and whether they take it now
	[[nodiscard]] input::box_keyboard::Boxes KeyboardBoxes() const;
	[[nodiscard]] bool BoxTakesKeyboard() const { return input::box_keyboard::WantsKeys(KeyboardBoxes()); }
	/// The window's point on the chat's layout, and back
	[[nodiscard]] glm::ivec2 ToChatControls(glm::ivec2 screen, glm::u16vec2 resolution);
	[[nodiscard]] glm::ivec2 FromChatControls(glm::ivec2 layout, glm::u16vec2 resolution);
	/// The window's point on the incoming message's layout, and back
	[[nodiscard]] glm::ivec2 ToIncomingMessages(glm::ivec2 screen, glm::u16vec2 resolution);
	[[nodiscard]] glm::ivec2 FromIncomingMessages(glm::ivec2 layout, glm::u16vec2 resolution);
	/// What a click on the button of the incoming message does: the camera can follow the player's creature, and the
	/// message goes
	void ClickIncomingMessage(bool rightButton);
	/// The window's point on the custom music controls' layout
	[[nodiscard]] glm::ivec2 ToMusicControls(glm::ivec2 screen, glm::u16vec2 resolution);
	/// The custom music controls' point on the window
	[[nodiscard]] glm::ivec2 FromMusicControls(glm::ivec2 layout, glm::u16vec2 resolution);
	/// Whether a dialog is up taking the mouse: the menu, or the start-of-game question
	[[nodiscard]] bool IsDialogOpen() const noexcept
	{
		return _menu->IsOpen() || _skipBox->IsActive() || _endGameBox->IsOpen() || _landInfoBox->IsActive() ||
		       _helpPageBox->IsActive();
	}
	/// Whether the front end's pointer shows: a box of the front end takes the mouse. The player's hand is away while it
	/// shows, also in the temple.
	[[nodiscard]] bool FrontEndPointerOn() const;
	/// Whether the picture of the cannon view of Creature Isle is on the screen
	[[nodiscard]] bool ShowsCannonView() const { return _cannonShown > 0.0f; }
	/// Whether the active box has a background: the menu and its questions, the start-of-game question, the new
	/// player's box, the save game room's boxes, or the tattoo editor in its own frame
	[[nodiscard]] bool IsBoxWithBackgroundActive() const noexcept
	{
		return _menu->IsOpen() || _skipBox->IsActive() || _newPlayerBox->IsActive() || _saveGameBoxes->IsActive() ||
		       _staffQuestionBox->IsActive() || _endGameBox->IsOpen() || _multiplayerBoxes->IsActive() ||
		       _landInfoBox->IsActive() || _helpPageBox->IsActive() || (_tattooEditor->IsOpen() && _tattooEditor->IsFramed());
	}
	/// The boxes of the multiplayer front end over the temple's future room
	[[nodiscard]] MultiplayerBoxes& GetMultiplayerBoxes() noexcept { return *_multiplayerBoxes; }
	[[nodiscard]] const MultiplayerBoxes& GetMultiplayerBoxes() const noexcept { return *_multiplayerBoxes; }
	/// The multiplayer front end opens on its first box, and takes the mouse and the keyboard while it is up
	void OpenMultiplayer(std::unique_ptr<MultiplayerFrontEnd> frontEnd);
	bool ProcessMultiplayerEvent(const SDL_Event& event);

	/// Asks a new player for their name, over the front end's swirling backdrop; Cancel shows only when someone has a
	/// profile. checkName says whether a name may be taken
	void ShowNewPlayerBox(bool canCancel, NewPlayerBox::CheckName checkName);
	/// The new player's box takes the mouse and the keyboard; true when it took the event
	/// The new player's box during play, from the Players page: the screen goes to the front end's backdrop as on a
	/// first start
	void ShowNewPlayerBoxOverGame(bool canCancel, NewPlayerBox::CheckName checkName);
	bool ProcessNewPlayerBoxEvent(const SDL_Event& event, glm::u16vec2 resolution);
	[[nodiscard]] NewPlayerBox& GetNewPlayerBox() noexcept { return *_newPlayerBox; }
	/// The box in which the player chooses the land of a skirmish, over the swirls of the front end's backdrop. The box shows
	/// the names of the lands in the order of the list.
	void ShowSkirmishBox(std::vector<std::u16string> lands, bool tykeKept);
	/// The skirmish box after Start Skirmish Game: the screen goes to the front end's backdrop over the game that ended
	void ShowSkirmishBoxOverGame(std::vector<std::u16string> lands, bool tykeKept);
	/// The skirmish box takes the mouse and the keyboard; true when it took the event
	bool ProcessSkirmishBoxEvent(const SDL_Event& event, glm::u16vec2 resolution);
	[[nodiscard]] SkirmishBox& GetSkirmishBox() noexcept { return *_skirmishBox; }
	[[nodiscard]] const SkirmishBox& GetSkirmishBox() const noexcept { return *_skirmishBox; }
	/// The front end's backdrop covers the game for a box over it: while the box is up, and while the screen fades to
	/// black after it
	[[nodiscard]] bool ShowsBoxOverGame() const noexcept { return _boxOverGameFade.has_value(); }
	/// The save game room's question and name box, over the temple
	[[nodiscard]] SaveGameBoxes& GetSaveGameBoxes() noexcept { return *_saveGameBoxes; }
	/// A save did not write its world files completely: the box tells the player "An error has occurred!" with an OK
	void ShowSaveProblem();
	/// The script of the land gives a command for the land information box: a title that shows the box with an empty
	/// list, or a line at the end of its list
	void ApplyLandMessage(std::u16string text, bool starts);
	/// The land information box takes the mouse and the keyboard while it shows; true when it took the event
	bool ProcessLandInfoBoxEvent(const SDL_Event& event);
	/// The help page shows. Its box takes the mouse and the keyboard while it shows.
	void ShowHelpPage();
	[[nodiscard]] HelpPageBox& GetHelpPageBox() noexcept { return *_helpPageBox; }
	[[nodiscard]] const HelpPageBox& GetHelpPageBox() const noexcept { return *_helpPageBox; }
	[[nodiscard]] LandInfoBox& GetLandInfoBox() noexcept { return *_landInfoBox; }
	[[nodiscard]] const LandInfoBox& GetLandInfoBox() const noexcept { return *_landInfoBox; }
	/// The end box of a skirmish or a network game opens. It closes the game's menu and a message with an OK.
	void OpenEndGameBox(EndGameBox::Contents contents);
	/// All the boxes of the game close before the end box of a game end opens: the tattoo editor lets go of its creature,
	/// and the land information box, the menu and a message with an OK close
	void CloseBoxesForGameEnd();
	/// Closes the boxes before a testbed scenario loads: the boxes of a game end, and any question of the staff or of the
	/// save game room, with no answer
	void CloseBoxesForScenario();
	/// The end box of a skirmish or a network game
	[[nodiscard]] EndGameBox& GetEndGameBox() noexcept { return *_endGameBox; }
	[[nodiscard]] const EndGameBox& GetEndGameBox() const noexcept { return *_endGameBox; }
	/// Another god is out of the game: the box tells the player "<name> is out of the game." with an OK
	void ShowGodOut(std::u16string_view name);
	/// The box with OK that tells that a player left the network game
	void ShowPlayerLeft(std::u16string_view name);
	/// The connection to the network game is lost: the box tells the player "Connection to network game has been lost.
	/// Cannot continue." with an OK
	void ShowConnectionLost();
	/// The game server took the player out of the game for the lobby's host: the box tells the player "<name> has kicked
	/// you from the game." with an OK, with the name of the room. The OK goes as the OK of the lost connection does.
	void ShowKicked(std::u16string_view roomName);
	/// The game server refused the player because a file of the game data is not the server's: the box shows the text
	/// with an OK (deviation 266). The OK goes as the OK of the lost connection does.
	void ShowDataRefused(std::u16string_view text);
	/// The box of the lost connection went since this was last asked: true once. The OK goes back to the network front
	/// end.
	[[nodiscard]] bool TakeConnectionLostOk() { return std::exchange(_connectionLostOk, false); }
	/// The end box takes the mouse while it is open; true when it took the event
	bool ProcessEndGameBoxEvent(const SDL_Event& event);
	/// A network game resynchronises this computer's world with the server's: the words "Resynchronising..." show at the
	/// top of the screen while it does
	void ShowResync(bool shown) noexcept { _resyncShown = shown; }
	/// A lobby game waits for the players that still load the world: the lines show at the top of the screen, under the
	/// place of "Resynchronising...". No lines when the game does not wait.
	void ShowLoadWait(std::vector<std::u16string> lines) { _loadWaitLines = std::move(lines); }
	/// No message came from the game server for a short time: red text at the top left shows the seconds of the silence,
	/// such as "24.3s". None when there is no silence.
	void ShowServerSilence(std::optional<std::u16string> text) { _serverSilenceText = std::move(text); }
	[[nodiscard]] const std::optional<std::u16string>& GetServerSilence() const { return _serverSilenceText; }
	/// Tests: the text of a silence shows and counts up from this time of the draw, in milliseconds, while no network game
	/// shows a silence. None stops it.
	void StageServerSilence(std::optional<uint32_t> fromMilliseconds) { _stagedSilenceFrom = fromMilliseconds; }
	/// The world stayed out of step with the server's after the last try: the box asks "Warning. The game may not be
	/// synchronised on your machine. Continue?" with a Yes and a No
	void AskOutOfSync();
	/// The player's answer to the out-of-sync box, once: true to play on, false to leave the game
	[[nodiscard]] std::optional<bool> TakeOutOfSyncAnswer() { return std::exchange(_outOfSyncAnswer, std::nullopt); }
	/// A question of the trip to the Gods' Playground, by the name of its text, in the box with a Yes and a No
	void AskTripQuestion(std::string_view textName);
	/// Whether the question of the trip waits for its answer
	[[nodiscard]] bool IsTripQuestionUp() const noexcept { return _tripAsked; }
	/// The player's answer to the question of the trip, once: true for Yes
	[[nodiscard]] std::optional<bool> TakeTripAnswer() { return std::exchange(_tripAnswer, std::nullopt); }
	/// "Are you sure you want to start a completely new game?" in the box with a Yes and a No, which Escape asks once the
	/// game is over, as does a click on the door of a room of pictures. While the question is up, it stays as it is.
	void AskNewGameQuestion() override;
	/// The player's answer to the question about a new game, once: true for Yes
	[[nodiscard]] std::optional<bool> TakeNewGameAnswer() { return std::exchange(_newGameAnswer, std::nullopt); }
	/// The box of the menu that has the input now, for the question of the trip
	[[nodiscard]] playground_trip::MenuBox GetTripMenuBox() const noexcept;
	/// Whether a box on the screen stops F2 from asking the question of the trip. Over the open menu, F2 can ask.
	[[nodiscard]] bool BoxRefusesTrip() const noexcept;
	/// The save game room's boxes take the mouse and the keyboard while one is up; true when they took the event
	bool ProcessSaveGameBoxesEvent(const SDL_Event& event);
	bool ProcessStaffQuestionEvent(const SDL_Event& event);
	/// The questions of the staff of the game, and their answers
	void UpdateStaffQuestion(float deltaSeconds);
	/// The name of a saved game that the named zoom tooltip shows. The tooltip keeps the last name given.
	void SetToolTipName(std::u16string name) override { _toolTipName = std::move(name); }
	/// The screen of the front end: the backdrop that swirls by the milliseconds of the frame, the new player's box or the
	/// skirmish box, and the pointer, under black of an alpha
	void DrawNewPlayerScreen(glm::u16vec2 resolution, glm::ivec2 mouse, uint32_t milliseconds, float frameMilliseconds,
	                         uint8_t black);
	/// What the logo effect draws over its sky and its dots in a frame
	struct LogoEffectOverlay
	{
		/// The whole window, and the effect's own 4:3 screen in it
		glm::u16vec2 resolution;
		glm::ivec2 origin;
		logo_effect::Screen screen;
		std::u16string_view text;
		/// The Lionhead logo shows its trademark sign
		bool tradeMark;
		/// The processor makes the game show the sponsor's logo
		bool sponsor;
		uint8_t textAlpha;
		uint8_t logoAlpha;
		uint8_t fade;
	};
	/// Reads the sponsor's logo and its label for the logo effect
	void PrepareLogoEffect();
	/// Lets the sponsor's logo go once the logo effect is done
	void ReleaseLogoEffect();
	/// The texture of the logo effect's dots: the text texture
	[[nodiscard]] const graphics::Texture2D* GetLogoDotTexture() const noexcept { return _gatheringText.get(); }
	/// The logo effect's text, the sponsor's logo, the trademark sign and the fade to black, in the effect's overlay pass
	void DrawLogoEffectOverlay(const LogoEffectOverlay& overlay);
	/// The logo effect's picture over the whole window
	void DrawLogoEffectPicture(glm::u16vec2 resolution, const graphics::Texture2D& picture);
	/// The menu greets the player by their profile's name and shows its creature's name and symbol
	/// The menu as the player's profile has it: greeting them, with their creature's name, symbol and options
	/// The front end's swirling backdrop over the screen's 4:3 box, the swirls turning by the frame's milliseconds
	void DrawMenuBackdrop(glm::u16vec2 resolution, float frameMilliseconds);
	void SetPlayerProfile(std::u16string_view name, std::u16string_view creatureName, int symbol,
	                      const player_profiles::Settings& kept);

	/// The tattoo editor's dialog, shown while the tattoo editor is open
	[[nodiscard]] TattooEditorDialog& GetTattooEditor() noexcept { return *_tattooEditor; }
	/// For the testbed: the tattoo editor works as in a network game, also in a game alone
	void SetTattooEditorAsNetworkGame(bool asNetworkGame) noexcept { _tattooEditorAsNetworkGame = asNetworkGame; }
	/// The mouse buttons held down while the tattoo editor takes the mouse: the left one, and any of them
	[[nodiscard]] bool IsTattooEditorLeftHeld() const noexcept override { return _leftButtonDown; }
	[[nodiscard]] bool IsTattooEditorButtonHeld(bool turnBeforeDraw) const noexcept override
	{
		return _tattooEditor->IsOpen() && _boxButtonsHeld.Drawn(turnBeforeDraw);
	}
	[[nodiscard]] const TextDatabase& GetTexts() const noexcept override { return _texts; }
	/// The dialogs' font, which the temple's scrolls are written in too
	[[nodiscard]] const GameFont& GetFont() const noexcept override { return _font; }
	/// The font's glyphs, white with their coverage in alpha
	[[nodiscard]] const graphics::Texture2D& GetFontTexture() const noexcept override { return *_fontTexture; }

	/// Words shown over the screen, wrapped across the dialogs' 800 by 600 and 60 high from its top
	void SetMessage(std::optional<Message> message) override { _message = std::move(message); }
	void SetCaption(std::optional<Caption> caption) override { _caption = std::move(caption); }

	/// What the hand shows for what it is over
	[[nodiscard]] ToolTips& GetToolTips() noexcept override { return _toolTips; }
	/// The colour over the whole screen, over the interface too, which the temple fades in and out by
	[[nodiscard]] ScreenFade& GetScreenFade() noexcept override { return _screenFade; }
	/// Where on the screen the hand is, in pixels, which the tooltip is drawn by, or nowhere to show none
	void SetHandOnScreen(std::optional<glm::vec2> position) override { _handOnScreen = position; }

	[[nodiscard]] bool IsMenuOpen() const noexcept override { return _menu->IsOpen(); }
	[[nodiscard]] bool IsFrontEndBoxActive() const override;
	void OpenOptions() override;
	void CloseMenu() override;
	void SetMenuInsideTemple(bool inside) override;
	[[nodiscard]] bool IsSaveBoxActive() const noexcept override { return _saveGameBoxes->IsActive(); }
	void AskSaveQuestion(std::u16string question) override;
	void AskSaveName(std::u16string_view name) override;
	[[nodiscard]] std::optional<SaveAnswer> TakeSaveAnswer() override { return _saveGameBoxes->TakeAnswer(); }
	[[nodiscard]] std::u16string_view GetSaveName() const override;
	void SetStoryHistoryShown(bool shown) override;
	[[nodiscard]] std::optional<help::StoryTurn> TakeStoryHistoryTurn() override { return _storyHistoryBox->TakeTurn(); }
	/// The creature's status panel shown this frame, or none. It shows its reward row when the values have a reward,
	/// and near the top of the screen without one, as while the camera follows a creature.
	void SetCreaturePanel(std::optional<creature_panel::Values> values) { _creaturePanel = values; }
	/// The fight's panel shown this frame, or none: each fighter's name over its health and stamina
	void SetFightPanel(std::optional<creature_fight_hud::Values> values) { _fightPanel = std::move(values); }
	/// The text of the player's own ping in the top left corner this frame, or none (deviation 143)
	void SetPingLine(std::optional<std::u16string> text) { _pingLine = std::move(text); }
	/// A number floating up from a point of the world, where it is on the screen this frame
	struct FloatingNumber
	{
		glm::vec2 screen;
		std::u16string text;
		/// Its colour, 0xAARRGGBB; drawn at its alpha over a black shadow
		uint32_t colour;
		uint8_t alpha;
		/// Its point in the world, which sorts it among the see-through things
		glm::vec3 point {0.0f};
		/// The depth of its point in front of the camera. The world in front of the number hides it.
		float depth {0.0f};
	};
	/// The words of a learning mark over a creature: the share it has learnt, centred on a point of the screen
	struct LearningText
	{
		glm::vec2 screen;
		std::u16string text;
		/// 0..1; drawn in its colour over a black shadow
		float alpha;
		/// The depth of its point in front of the camera. The world in front of the words hides them.
		float depth {0.0f};
		/// The place of its mark in the order that the game draws the marks in
		uint32_t mark {0};
		/// The colour of the words, 0..1
		glm::vec3 colour {1.0f, 1.0f, 0.0f};
	};
	/// The camera's helper icons by the hand this frame, from the world camera or a tutorial demonstration; none while
	/// they aren't drawn, when their fades hold where they are
	struct HandTricons
	{
		/// The hand on the screen, and the cursor it follows this frame, in whole pixels
		glm::ivec2 hand {0};
		glm::ivec2 cursor {0};
		/// An icon's half-width in pixels
		float halfSize {0.0f};
		/// The icons wanted, as hand_tricons::icon, and the rotate arrow's turn in radians
		uint32_t icons {0};
		float rotateAngle {0.0f};
		/// The hand's state shows the camera icons: it holds nothing
		bool handStateShowsIcons {true};
		bool cinemaBars {false};
		/// They lean a quarter of the way from the hand towards the cursor
		bool leans {true};
		/// A demonstration plays: no cross, and its mouse by the icons lighting the buttons it holds
		bool demonstration {false};
		bool moveHeld {false};
		bool actionHeld {false};
		/// The world camera moves the view itself, and how the cross is nudged
		bool cameraBusy {false};
		hand_tricons::CrossNudge crossNudge {hand_tricons::CrossNudge::None};
		/// The interface hides the cross for a short time
		bool crossHidden {false};
		/// The frame's time
		float seconds {0.0f};
	};
	void SetHandTricons(std::optional<HandTricons> tricons)
	{
		_handTricons = tricons;
		_drawnCameraIcons.reset();
	}
	/// The camera icons that the last draw of the icons kept, after it took away the camera icons that the tooltips or the
	/// hand's state do not show; none when the icons were not drawn since they were last set
	[[nodiscard]] std::optional<uint32_t> GetDrawnCameraIcons() const { return _drawnCameraIcons; }
	/// The word of the newest dialogue text that a sung verse has reached, none while no verse plays, and the frame step
	/// of the glow's glide in milliseconds
	void SetSingAlong(std::optional<int32_t> word, int32_t stepMs)
	{
		_singAlongWord = word;
		_singAlongStepMs = stepMs;
	}
	/// The numbers floating up this frame, drawn the furthest first, under the interface
	void SetFloatingNumbers(std::vector<FloatingNumber> numbers) { _floatingNumbers = std::move(numbers); }
	void SetLearningTexts(std::vector<LearningText> texts) { _learningTexts = std::move(texts); }
	/// The villagers' name and details labels wanted this frame, in the order they are placed
	void SetVillagerLabels(std::vector<villager_labels::Request> labels) { _villagerLabels = std::move(labels); }
	[[nodiscard]] const std::vector<villager_labels::Request>& GetVillagerLabels() const noexcept { return _villagerLabels; }

private:
	/// A font with its glyphs, white with their coverage in alpha
	struct FontFace
	{
		GameFont font;
		std::unique_ptr<graphics::Texture2D> texture;
	};

	GameInterface(TextDatabase texts, GameFont font, std::unique_ptr<graphics::Texture2D> atlas,
	              std::unique_ptr<graphics::Texture2D> fontTexture, std::unique_ptr<graphics::Texture2D> symbols,
	              std::unique_ptr<graphics::Texture2D> mice, std::unique_ptr<graphics::Texture2D> atmos,
	              std::u16string_view playerName, MenuSettings settings);

	/// Every mouse event and key press goes to the start-of-game question while it is up
	bool ProcessSkipBoxEvent(const SDL_Event& event);
	/// The story history's buttons take the mouse only over a button; true when they took the event
	bool ProcessStoryHistoryEvent(const SDL_Event& event);
	bool ProcessMusicControlsEvent(const SDL_Event& event, glm::u16vec2 resolution);
	/// Shows the custom music controls when nothing that they must not show over is on the screen
	void UpdateMusicControls(bool dialogOpen);
	/// The incoming message's button takes the mouse only over the button; true when it took the event
	bool ProcessIncomingMessagesEvent(const SDL_Event& event, glm::u16vec2 resolution);
	/// Shows the incoming message as the custom music controls show, and steps the list of messages
	void UpdateIncomingMessages(bool dialogOpen, glm::u16vec2 resolution);
	/// The chat takes the mouse over its controls, and the keys while its line has them; true when it took the event
	bool ProcessChatEvent(const SDL_Event& event, glm::u16vec2 resolution);
	/// Shows the chat as the game lets it show, and sends what the player sent in it
	void UpdateChat(bool dialogOpen, glm::u16vec2 resolution);
	/// While the tattoo editor is open its dialog takes the mouse and keyboard
	bool ProcessTattooEditorEvent(const SDL_Event& event);
	/// What a key or a letter chose in the menu: the game takes it, and Continue closes the menu
	void TakeMenuAction(GameMenu::Action action);
	/// Opens the tattoo editor's dialog as the editor opens, and moves it on
	void UpdateTattooEditor(float deltaSeconds);
	/// The floating numbers, each ending at its point over its shadow
	void DrawFloatingNumbers(glm::u16vec2 resolution);
	void DrawLearningTexts(glm::u16vec2 resolution);
	/// The tooltip by the hand, its words and then its mouse
	void DrawToolTip(glm::u16vec2 resolution, Canvas& canvas, DialogPainter& painter);
	/// The creature's status panel, at the left of the screen
	void DrawCreaturePanel(glm::u16vec2 resolution);
	/// The fight's panel, at the top left of the screen
	void DrawFightPanel(glm::u16vec2 resolution);
	/// The player's own ping in the top left corner of the screen
	/// Gives true when the ping line shows
	bool DrawPingLine(glm::u16vec2 resolution, bool menuOpen, bool cinemaBars);
	/// The red text of the silence of the game server, at the top left, under the ping line when it shows
	void DrawServerSilence(glm::u16vec2 resolution, bool pingShown, uint32_t milliseconds);
	void DrawSilenceText(glm::u16vec2 resolution, bool pingShown, std::u16string_view text);
	/// A bar of the creature's panels in screen pixels: its framed box, its fill from its left (or its middle, with a line
	/// there) brightening towards where it ends, and shadows inside its frame
	void DrawStatBar(const creature_panel::Rect& bar, float fill, glm::u8vec3 colour, bool fromMiddle);
	/// The full-screen video playing, between the interface and the scripts' fade. Returns how wide the black bars at
	/// its sides are, on a screen wider than its 16:9 picture (none otherwise, and none without a video)
	int DrawVideo(glm::u16vec2 resolution);
	/// The tooltip's glow: a soft box of atmos.raw added round a rectangle
	void DrawGlow(glm::vec2 min, glm::vec2 max, glm::vec4 colour);
	void DrawGlow(Canvas& canvas, glm::vec2 min, glm::vec2 max, glm::vec4 colour);
	/// The scripts' dialogue: its see-through box above the bottom cinema bar with the "Continue" cue, then the hand's
	/// helper icons, then the dialogue's words
	/// Whether a dialog box is open over the game: the menu, a question box or another box with a frame
	[[nodiscard]] bool DialogBoxOpen() const;
	void DrawDialogue(glm::u16vec2 resolution, int barPixels);
	/// The words the scripts write across the screen, the newest first
	void DrawScriptTexts(glm::u16vec2 resolution);
	/// The trial clock of Creature Isle, while a script shows it
	void DrawIsleClock(glm::u16vec2 resolution);
	/// The scope, the power bar and the tapes over the view of the cannon camera of Creature Isle
	void DrawCannonOverlay(glm::u16vec2 resolution, uint32_t milliseconds);
	/// The camera's helper icons by the hand and, in a demonstration, its mouse
	void DrawHandTricons(glm::u16vec2 resolution);
	/// The row of hints of the gestures the hand waits for: each gesture's picture and the dots running along it (the
	/// leashes' collars over them are drawn with the scene)
	void DrawGestureHints(glm::u16vec2 resolution);
	/// A sheet of the gestures' pictures, sixteen to a sheet, which the hints and a tip's gesture codes show. It comes
	/// from the texture cache, and is null when it is not there.
	[[nodiscard]] static const graphics::Texture2D* GestureSheet(size_t sheet);
	/// The sprite sheet that the running dots of the gestures' hints come from, from the texture cache. Null when it is
	/// not there.
	[[nodiscard]] static const graphics::Texture2D* DotSheet();
	/// One word of the dialogue, cut to the box's top and bottom
	void DrawDialogueRun(const help::TextRun& run);
	/// The villagers' labels: placed in turn so none covers another, then drawn the furthest first
	void DrawVillagerLabels(glm::u16vec2 resolution);
	/// The tip bubble over the "did you know" sign tapped last, with the pointer over it keeping it up
	void DrawTipBubble(glm::u16vec2 resolution, glm::ivec2 mouse);
	/// The pictures of gestures and controls on the temple's scroll that the camera is close to
	void DrawTempleScrollPictures(glm::u16vec2 resolution);
	/// The bubbles of the chat over the creatures, with the pointer over a bubble keeping it up
	void DrawChatBubbles(glm::u16vec2 resolution, glm::ivec2 mouse);
	/// A run of the bubble's words' width as the bubble measures it
	[[nodiscard]] float BubbleTextWidth(std::u16string_view text, float size) const;
	/// A line of the bubble's words in a colour, fading from its top to its bottom
	void DrawBubbleLine(const help::tip_bubble::Line& line, glm::vec3 colour);
	/// The same, on another canvas
	void DrawBubbleLine(Canvas& canvas, const help::tip_bubble::Line& line, glm::vec3 colour);
	/// The same, in another font
	void DrawBubbleLine(Canvas& canvas, const help::tip_bubble::Line& line, glm::vec3 colour, const GameFont& font,
	                    const graphics::Texture2D* texture);
	/// The picture of the control that does a tip's action: its mouse buttons or its key cap
	void DrawBubbleControl(const help::tip_bubble::ControlIcon& icon, std::span<const input::KeyBinding> bindings,
	                       float pixelScale);
	/// The "Continue" cue at the right of the dialogue box, so far through its fade
	/// Keep the picture of the "Continue" cue from the input of the move action, if it has none yet
	void KeepClickCuePicture();
	void DrawClickCue(const help::TextRegion& box, float share);
	/// The control icons the newest text asks for at the right of the dialogue box: the camera keys' cap in its top
	/// third, any other action's mouse or key in its bottom third
	void DrawControlIcons(const help::TextFrame& frame, const help::DialogueText& dialogue);
	/// The font of the dialogue's words: the advisors each have their own, and j0 stands in for one that is missing
	[[nodiscard]] std::pair<const GameFont*, const graphics::Texture2D*> DialogueFont(help::TextFont font) const;

	TextDatabase _texts;
	GameFont _font;
	std::unique_ptr<graphics::Texture2D> _atlas;
	std::unique_ptr<graphics::Texture2D> _fontTexture;
	/// The font's glyphs at full height, for text scaled up past the default screen's size
	std::unique_ptr<graphics::Texture2D> _fullFontTexture;
	std::unique_ptr<graphics::Texture2D> _symbols;
	std::unique_ptr<graphics::Texture2D> _mice;
	/// The picture of the "Continue" cue and the row of the mouse, kept from the moment that the cue starts until the
	/// text stops its wait for a click
	struct ClickCuePicture
	{
		help::control_icons::ActionPicture picture;
		int mouseRow {0};
	};
	std::optional<ClickCuePicture> _clickCuePicture;
	/// The atmosphere texture of glows and arrows
	std::unique_ptr<graphics::Texture2D> _atmos;
	/// The tip bubble's texture of box corners and tails
	std::unique_ptr<graphics::Texture2D> _gatheringText;
	/// Whether the advisors' words were drawn at the last frame
	bool _dialogueWordsDrawn {false};
	/// The sing-along's glow under the word of a sung verse
	help::sing_along::Highlight _singAlong;
	std::optional<int32_t> _singAlongWord;
	int32_t _singAlongStepMs {0};
	/// The good advisor's font f1 and the evil one's f3, which their words in the dialogue are in
	std::optional<FontFace> _goodAdvisorFont;
	std::optional<FontFace> _evilAdvisorFont;
	Canvas _canvas;
	Canvas _pointerCanvas {graphics::RenderPass::Cursor};
	/// The pointer over a debug window: the game does not draw it, so a picture of the screen leaves it out
	Canvas _debugPointerCanvas {graphics::RenderPass::DebugCursor};
	/// The labels in the world that the world in front of them hides, and that go before the scene: the temple scroll's
	/// pictures
	Canvas _worldLabelsCanvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater};
	/// The labels in the world that the scene's main pass submits at the points where the game adds them: the chat
	/// bubbles, the learning words, the floating numbers, the villagers' names and the tip bubble, in the order of
	/// graphics::WorldLabelGroup
	std::array<Canvas, graphics::k_WorldLabelGroupCount> _groupedLabelCanvases {
	    Canvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater},
	    Canvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater},
	    Canvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater},
	    Canvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater},
	    Canvas {graphics::RenderPass::WorldLabels, Canvas::DepthTest::NearerIsGreater},
	};
	/// The groups of labels that this frame drew and that are not submitted yet
	graphics::WorldLabelSubmits _groupedLabelsWaiting;
	/// The canvas of a group of the labels in the world
	[[nodiscard]] Canvas& GroupedLabelCanvas(graphics::WorldLabelGroup group)
	{
		return _groupedLabelCanvases.at(static_cast<size_t>(group));
	}
	/// The cinema bars, under the advisors near the screen
	Canvas _cinemaBarsCanvas {graphics::RenderPass::CinemaBars};
	/// What the tattoo editor draws over the creature that it shows from the main menu
	Canvas _menuCreatureCanvas {graphics::RenderPass::MenuCreatureOverlay};
	/// The fades over the falling spell's film and the creature that the film shows
	Canvas _filmOverlayCanvas {graphics::RenderPass::FilmOverlay};
	/// What the logo effect draws over its sky and its dots
	Canvas _logoCanvas {graphics::RenderPass::LogoEffectOverlay};
	DialogPainter _painter;
	DialogPainter _menuCreaturePainter;
	/// Draws over the falling spell's film and the creature that the film shows
	DialogPainter _filmOverlayPainter;
	DialogPainter _logoPainter;
	std::unique_ptr<graphics::Texture2D> _sponsorLogo;
	std::unique_ptr<graphics::Texture2D> _sponsorLabel;
	std::unique_ptr<GameMenu> _menu;
	/// Made once and kept, so that the answer picked stays picked
	std::unique_ptr<SkipBox> _skipBox;
	std::optional<new_game_choice::Choice> _skipBoxAnswer;
	std::unique_ptr<StoryHistoryBox> _storyHistoryBox;
	std::unique_ptr<TattooEditorDialog> _tattooEditor;
	bool _tattooEditorAsNetworkGame {false};
	std::unique_ptr<NewPlayerBox> _newPlayerBox;
	std::unique_ptr<SkirmishBox> _skirmishBox;
	std::unique_ptr<LandInfoBox> _landInfoBox;
	std::unique_ptr<HelpPageBox> _helpPageBox;
	std::unique_ptr<SaveGameBoxes> _saveGameBoxes;
	std::unique_ptr<StaffQuestionBox> _staffQuestionBox;
	std::unique_ptr<EndGameBox> _endGameBox;
	bool _resyncShown {false};
	std::vector<std::u16string> _loadWaitLines;
	std::optional<std::u16string> _serverSilenceText;
	std::optional<uint32_t> _stagedSilenceFrom;
	/// The out-of-sync box is up and waits for its answer
	bool _outOfSyncAsked {false};
	bool _connectionLostShown {false};
	bool _connectionLostOk {false};
	std::optional<bool> _outOfSyncAnswer;
	/// The question of the trip to the Gods' Playground is up and waits for its answer
	bool _tripAsked {false};
	std::optional<bool> _tripAnswer;
	/// The question about a new game is up and waits for its answer
	bool _newGameAsked {false};
	std::optional<bool> _newGameAnswer;
	std::unique_ptr<MultiplayerBoxes> _multiplayerBoxes;
	std::u16string _toolTipName;
	std::unique_ptr<CustomMusicControls> _musicControls;
	std::unique_ptr<IncomingMessageStrip> _incomingMessages;
	std::unique_ptr<ChatControls> _chatControls;
	/// The chat started the text input of the window
	bool _chatTextInput {false};
	/// The boxes that take the typed characters, one character in each frame
	enum class TypedHandler : uint8_t
	{
		NewPlayer,
		SaveGame,
		StaffQuestion,
		Multiplayer,
		Chat,
		Menu,
		TattooEditor,
	};
	/// The text box that has the keyboard. Two different values are two different boxes.
	struct TypedBox
	{
		TypedHandler handler {TypedHandler::Menu};
		int page {0};
		bool covered {false};

		[[nodiscard]] bool operator==(const TypedBox&) const noexcept = default;
	};
	/// How a box takes the characters of the typed queue
	[[nodiscard]] static input::typed_queue::Taker TakerOf(TypedHandler handler) noexcept;
	/// The text box that takes the typed characters now, as ProcessEvent chooses it. None when no text box has the
	/// keyboard.
	[[nodiscard]] std::optional<TypedBox> TypedTarget() const;
	/// Puts a typed character, or Return, Backspace or Escape, into the typed queue. True when the queue took the event.
	bool QueueTyped(const SDL_Event& event, glm::u16vec2 resolution);
	/// The typed characters that wait for the text box
	input::typed_queue::TypedQueue _typed;
	/// The box that the characters in the queue are for
	std::optional<TypedBox> _typedBox;
	/// The size of the window when the queue last took a character
	glm::u16vec2 _typedResolution {0, 0};
	/// True while a character from the queue goes to its box
	bool _typedDelivery {false};
	/// The area of the screen near which the window of the input method last opened: its left, top, width and height
	std::optional<glm::ivec4> _textInputArea;
	/// The front end's backdrop: its texture, repeating, its swirls and the two layers' texture coordinates
	std::unique_ptr<graphics::Texture2D> _backdrop;
	std::optional<menu_backdrop::Swirls> _backdropSwirls;
	std::array<menu_backdrop::Layer, menu_backdrop::k_Layers> _backdropLayers {};
	menu_backdrop::Pace _backdropPace;
	/// The picture of the cannon view, which only Creature Isle has. None until the first cannon view of the run.
	std::unique_ptr<graphics::Texture2D> _cannonPicture;
	/// How much the overlay of the cannon view shows, its last power, and the clock when it was last drawn
	float _cannonShown {0.0f};
	float _cannonStrength {0.0f};
	std::optional<uint32_t> _lastCannonTicks;
	/// The clock when the backdrop was last drawn over the game, none while it isn't
	std::optional<uint32_t> _lastBackdropTicks;
	/// The black of the new player's box's screen over the game, from the Players page, while it is up or fading
	std::optional<menu_backdrop::Fade> _boxOverGameFade;
	/// Whether the left mouse button is down, as the tattoo editor's dialog has seen it
	bool _leftButtonDown {false};
	/// The flag that a mouse button is held, as the creature of the tattoo editor reads it
	box_buttons::HeldFlag _boxButtonsHeld;
	std::optional<Message> _message;
	std::optional<Caption> _caption;
	void DrawCaption(glm::u16vec2 resolution);
	std::vector<villager_labels::Request> _villagerLabels;
	ToolTips _toolTips;
	ScreenFade _screenFade;
	std::unique_ptr<graphics::VideoOverlay> _video;
	std::optional<glm::vec2> _handOnScreen;
	std::optional<creature_panel::Values> _creaturePanel;
	std::optional<creature_fight_hud::Values> _fightPanel;
	std::optional<std::u16string> _pingLine;
	std::vector<FloatingNumber> _floatingNumbers;
	std::vector<LearningText> _learningTexts;
	/// For each of the learning texts in the last Draw, its mark and its part of the canvas of the learning words
	std::vector<std::pair<uint32_t, size_t>> _learningWordParts;
	std::optional<HandTricons> _handTricons;
	std::optional<uint32_t> _drawnCameraIcons;
	/// The helper icons' strengths, and whether the demonstration's mouse is left of them
	hand_tricons::Fades _tricons {};
	bool _demoMouseOnLeft {false};
	/// Whether the tooltip is left of the hand, which it moves to in the right third of the screen and from in the left
	bool _toolTipOnLeft {false};
	GameMenu::Action _action {GameMenu::Action::None};
};

} // namespace openblack::gui
