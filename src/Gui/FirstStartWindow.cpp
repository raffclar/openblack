/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FirstStartWindow.h"

#include <cfloat>

#include <string>

#include <imgui.h>

namespace openblack::gui::first_start
{
namespace
{

using online::first_start::Step;

/// The width of the window in pixels
constexpr float k_Width = 560.0f;
/// The colour of the text of a problem
constexpr ImVec4 k_ProblemColour {1.0f, 0.45f, 0.4f, 1.0f};

void Problem(std::string_view text)
{
	if (text.empty())
	{
		return;
	}
	ImGui::PushStyleColor(ImGuiCol_Text, k_ProblemColour);
	ImGui::TextWrapped("%.*s", static_cast<int>(text.size()), text.data());
	ImGui::PopStyleColor();
}

void Wrapped(std::string_view text)
{
	ImGui::TextWrapped("%.*s", static_cast<int>(text.size()), text.data());
}

/// The start with no network when the site did not answer and the kept folder is complete
Action PlayWithNoNetwork(const View& view, Action action)
{
	if (!view.flow.CanPlayWithNoNetwork())
	{
		return action;
	}
	ImGui::Spacing();
	Wrapped("The folder holds all the game files. You can play now with no network.");
	if (ImGui::Button("Play with no network"))
	{
		return Action::PlayWithNoNetwork;
	}
	return action;
}

/// The sign-in with the name and the password
Action SignIn(const View& view, Fields& fields, bool sending)
{
	Wrapped("openblack needs the game files of Black & White. Sign in with your account of the site to get them.");
	ImGui::Spacing();
	Problem(view.flow.GetMessage());
	ImGui::BeginDisabled(sending);
	auto action = Action::None;
	if (ImGui::IsWindowAppearing())
	{
		ImGui::SetKeyboardFocusHere();
	}
	ImGui::InputText("Name", fields.name.data(), fields.name.size());
	if (ImGui::InputText("Password", fields.password.data(), fields.password.size(),
	                     ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue))
	{
		action = Action::SignIn;
	}
	if (ImGui::Button(sending ? "Signing in..." : "Sign in"))
	{
		action = Action::SignIn;
	}
	ImGui::EndDisabled();
	action = PlayWithNoNetwork(view, action);
	ImGui::Spacing();
	ImGui::Separator();
	Wrapped(online::first_start::k_OwnInstallText);
	return sending ? Action::None : action;
}

/// The choice of the folder of the game files
Action Folder(const View& view, Fields& fields)
{
	auto action = Action::None;
	if (!view.account.empty())
	{
		ImGui::Text("Signed in as %.*s", static_cast<int>(view.account.size()), view.account.data());
	}
	Wrapped("The game files go into this folder. They need about 750 MB of space on the disk.");
	Problem(view.flow.GetMessage());
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::InputText("##folder", fields.folder.data(), fields.folder.size(), ImGuiInputTextFlags_EnterReturnsTrue))
	{
		action = Action::ChooseFolder;
	}
	if (ImGui::Button("Download the game files"))
	{
		action = Action::ChooseFolder;
	}
	ImGui::SameLine();
	if (ImGui::Button("Sign in with another account"))
	{
		action = Action::SignInAgain;
	}
	return action;
}

/// The progress of the download
Action Downloading(const View& view)
{
	auto action = Action::None;
	const auto folder = view.flow.GetFolder().u8string();
	ImGui::TextWrapped("The game gets the game files into %.*s", static_cast<int>(folder.size()),
	                   reinterpret_cast<const char*>(folder.data()));
	const auto text = online::first_start::ProgressText(view.progress);
	ImGui::ProgressBar(online::first_start::ProgressFraction(view.progress), ImVec2(-FLT_MIN, 0.0f), text.c_str());
	Wrapped("The game starts when all the files are there. When you stop, the next start continues the download.");
	if (ImGui::Button("Stop"))
	{
		action = Action::Stop;
	}
	return action;
}

/// A refusal of the site: its reason and the text of the -g switch
Action Refused(const View& view)
{
	auto action = Action::None;
	Problem(view.flow.GetMessage());
	ImGui::Spacing();
	Wrapped(online::first_start::k_OwnInstallText);
	ImGui::Spacing();
	if (ImGui::Button("Sign in with another account"))
	{
		action = Action::SignInAgain;
	}
	return action;
}

/// A failure of the download
Action Failed(const View& view)
{
	auto action = Action::None;
	Problem(view.flow.GetMessage());
	if (ImGui::Button("Try again"))
	{
		action = Action::Retry;
	}
	ImGui::SameLine();
	if (ImGui::Button("Choose another folder"))
	{
		action = Action::ChangeFolder;
	}
	return PlayWithNoNetwork(view, action);
}

} // namespace

Action Draw(const View& view, Fields& fields)
{
	const ImVec2 centre(static_cast<float>(view.size.x) * 0.5f, static_cast<float>(view.size.y) * 0.5f);
	ImGui::SetNextWindowPos(centre, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(k_Width, 0.0f), ImVec2(k_Width, FLT_MAX));
	bool open = true;
	constexpr auto k_Flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
	                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
	if (!ImGui::Begin("openblack: the game files", &open, k_Flags))
	{
		ImGui::End();
		return open ? Action::None : Action::Quit;
	}
	auto action = Action::None;
	switch (view.flow.GetStep())
	{
	case Step::ResumingSession:
		Wrapped("Signing in...");
		break;
	case Step::SignIn:
		action = SignIn(view, fields, false);
		break;
	case Step::SigningIn:
		action = SignIn(view, fields, true);
		break;
	case Step::Folder:
		action = Folder(view, fields);
		break;
	case Step::Downloading:
		action = Downloading(view);
		break;
	case Step::Refused:
		action = Refused(view);
		break;
	case Step::Failed:
		action = Failed(view);
		break;
	case Step::Ready:
	case Step::Quit:
		break;
	}
	ImGui::Spacing();
	if (ImGui::Button("Quit"))
	{
		action = Action::Quit;
	}
	ImGui::End();
	return open ? action : Action::Quit;
}

} // namespace openblack::gui::first_start
