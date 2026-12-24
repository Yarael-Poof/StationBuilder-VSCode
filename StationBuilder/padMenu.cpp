#include "padMenu.h"
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <string>
#include <vector>

namespace
{
	const ImGuiDir ways[] = { ImGuiDir_Up, ImGuiDir_Down, ImGuiDir_Left, ImGuiDir_Right };
	const padButton wayButtons[] = { padButton::up, padButton::down, padButton::left, padButton::right };

	bool usable = false;           //a controller is in use
	bool on = false;               //the highlight is up
	std::array<bool, 6> keys{};    //down for ImGui: the four ways, A, B
	bool swallow = false;          //the press that brought the highlight up doesn't move it too
	bool nextPanel = false, bringUp = false;
	std::string first, orElse;
	//a press of the D-pad, to see if it moved anything
	struct
	{
		int frames = 0;            //since it (0: none)
		ImGuiDir way = ImGuiDir_None;
		ImGuiID window = 0, item = 0;
		ImVec2 scroll;
	} press;
	float scrolled = 0.f;
	int lost = 0;                  //frames with the highlight on nothing

	bool canGoTo(const ImGuiWindow* _w)
	{
		return _w->WasActive && !_w->Hidden && !(_w->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoInputs)) &&
			_w->DC.NavLayersActiveMask != 0;
	}
	//the icon column is a window for each button: they count as one panel
	bool isIcon(const ImGuiWindow* _w) { return (_w->Flags & ImGuiWindowFlags_NoBackground) != 0; }

	void goTo(ImGuiWindow* _w)
	{
		ImGui::FocusWindow(_w);
		ImGui::NavInitWindow(_w, true);
		ImGui::SetNavCursorVisible(true);
		GImGui->NavHighlightItemUnderNav = true;
		press.frames = 0;
		lost = 0;
	}

	ImGuiWindow* rootNow()
	{
		ImGuiWindow* w = GImGui->NavWindow;
		return w ? w->RootWindow : nullptr;
	}

	//the panel to start in: the one it was in last, or the one asked for, or the nearest to the top left
	ImGuiWindow* startIn(bool _asked)
	{
		if (_asked)
			for (const std::string& name : { first, orElse })
				if (ImGuiWindow* asked = ImGui::FindWindowByName(name.c_str()); asked && canGoTo(asked))
					return asked;
		if (ImGuiWindow* w = rootNow(); w && canGoTo(w))
			return w;
		ImGuiWindow* best = nullptr;
		for (ImGuiWindow* w : GImGui->Windows)
			if (canGoTo(w) && (!best || w->Pos.x + w->Pos.y < best->Pos.x + best->Pos.y))
				best = w;
		return best;
	}

	void toNextPanel()
	{
		//left to right, and down
		std::vector<ImGuiWindow*> panels;
		ImGuiWindow* icons = nullptr;
		for (ImGuiWindow* w : GImGui->Windows)
		{
			if (!canGoTo(w))
				continue;
			if (!isIcon(w))
				panels.push_back(w);
			else if (!icons || w->Pos.y < icons->Pos.y || (w->Pos.y == icons->Pos.y && w->Pos.x < icons->Pos.x))
				icons = w;
		}
		if (icons)
			panels.push_back(icons);
		if (panels.empty())
			return;
		std::sort(panels.begin(), panels.end(), [](const ImGuiWindow* _a, const ImGuiWindow* _b) {
			return _a->Pos.x != _b->Pos.x ? _a->Pos.x < _b->Pos.x : _a->Pos.y != _b->Pos.y ? _a->Pos.y < _b->Pos.y : _a->ID < _b->ID;
		});
		ImGuiWindow* now = rootNow();
		if (now && isIcon(now))
			now = icons;
		const auto at = std::find(panels.begin(), panels.end(), now);
		goTo(at == panels.end() || at + 1 == panels.end() ? panels.front() : *(at + 1));
	}

	//off the edge of a panel: the nearest one that way
	void hop(ImGuiDir _way)
	{
		ImGuiWindow* now = GImGui->NavWindow;
		if (!now)
			return;
		const ImGuiWindow* root = now->RootWindow;
		const ImRect from = GImGui->NavId ? ImGui::WindowRectRelToAbs(now, now->NavRectRel[GImGui->NavLayer]) : root->Rect();
		const bool across = _way == ImGuiDir_Left || _way == ImGuiDir_Right;
		const float sign = _way == ImGuiDir_Left || _way == ImGuiDir_Up ? -1.f : 1.f;
		ImGuiWindow* best = nullptr;
		float least = FLT_MAX;
		for (ImGuiWindow* w : GImGui->Windows)
		{
			if (w == root || !canGoTo(w))
				continue;
			const ImRect to = w->Rect();
			const ImVec2 apart = to.GetCenter() - from.GetCenter();
			const float along = (across ? apart.x : apart.y) * sign;
			//how far between their edges, each way (0: they overlap)
			const float gapX = std::max(0.f, std::max(to.Min.x - from.Max.x, from.Min.x - to.Max.x)), gapY = std::max(0.f, std::max(to.Min.y - from.Max.y, from.Min.y - to.Max.y));
			const float ahead = across ? gapX : gapY, aside = across ? gapY : gapX;
			if (along <= 1.f || (ahead <= 0.f && aside > 0.f))
				continue;
			const float far = ahead + aside * 3.f + std::abs(across ? apart.y : apart.x) * 0.01f;
			if (far < least)
			{
				least = far;
				best = w;
			}
		}
		if (best)
			goTo(best);
	}

	//ImGui-SFML reads a controller itself if ImGui's gamepad navigation is on as its Update starts. it reads it another way (see
	//controller.h), so it is turned on only once that has gone by
	void beforeFrame(ImGuiContext*, ImGuiContextHook*)
	{
		ImGuiIO& io = ImGui::GetIO();
		if (usable)
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
		io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
		//(a press of the D-pad is slower than a key's: it mustn't count as two)
		io.KeyRepeatDelay = on ? 0.45f : 0.275f;
		const ImGuiKey names[] = { ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight,
			ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadFaceRight };
		for (size_t i = 0; i < keys.size(); i++)
			io.AddKeyEvent(names[i], keys[i]);
	}

	void afterFrame(ImGuiContext* _g, ImGuiContextHook*)
	{
		if (!usable || !on)
			return;
		const bool popup = _g->OpenPopupStack.Size > 0;
		if (bringUp || nextPanel)
		{
			if (popup)
				ImGui::SetNavCursorVisible(true);
			else if (nextPanel)
				toNextPanel();
			else if (ImGuiWindow* w = startIn(true))
				goTo(w);
			bringUp = nextPanel = false;
			return;
		}
		//its panel closed: on to another
		const ImGuiWindow* root = rootNow();
		if (!popup && (!root || !canGoTo(root) || _g->NavId == 0))
		{
			if (++lost > 3)
				if (ImGuiWindow* w = startIn(false))
					goTo(w);
		}
		else
			lost = 0;
		if (press.frames > 0 && ++press.frames > 3)
		{
			const ImGuiWindow* w = _g->NavWindow;
			if (!popup && w && _g->ActiveId == 0 && w->ID == press.window && _g->NavId == press.item && w->Scroll.x == press.scroll.x && w->Scroll.y == press.scroll.y)
				hop(press.way);
			press.frames = 0;
		}
	}

	void attach()
	{
		static ImGuiContext* attached = nullptr;
		if (attached == ImGui::GetCurrentContext())
			return;
		attached = ImGui::GetCurrentContext();
		ImGuiContextHook hook;
		hook.Type = ImGuiContextHookType_NewFramePre;
		hook.Callback = beforeFrame;
		ImGui::AddContextHook(attached, &hook);
		hook.Type = ImGuiContextHookType_NewFramePost;
		hook.Callback = afterFrame;
		ImGui::AddContextHook(attached, &hook);
	}

	void putAway()
	{
		on = false;
		press.frames = 0;
		if (GImGui)
			ImGui::SetNavCursorVisible(false);
	}
}

namespace padMenu
{
	int windowFlags() { return usable ? 0 : ImGuiWindowFlags_NoNav; }
	bool active() { return on; }
	float scroll() { return scrolled; }

	void update(const gamepad& _pad, float _seconds, bool _keepWithStick, const char* _first, const char* _orElse)
	{
		attach();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
		usable = _pad.inUse();
		first = _first;
		orElse = _orElse;
		const padState& now = _pad.now();
		scrolled = usable ? now.rightY * _seconds * io.DisplaySize.y : 0.f;
		const bool stick = now.leftX != 0.f || now.leftY != 0.f;
		if (on && (!usable || (stick && !_keepWithStick) || io.MouseClicked[0] || io.MouseClicked[1]))
			putAway();
		keys = {};
		if (!usable)
			return;
		//(a question that has come up is answered with it at once)
		const bool asked = ImGui::GetTopMostPopupModal() != nullptr;
		bool held = false, pressed = false;
		for (size_t i = 0; i < 4; i++)
		{
			held = held || _pad.held(wayButtons[i]);
			pressed = pressed || _pad.pressed(wayButtons[i]);
		}
		if (!held)
			swallow = false;
		if (!on && (pressed || _pad.pressed(padButton::view) || asked))
		{
			on = bringUp = true;
			swallow = held;
		}
		else if (on && _pad.pressed(padButton::view))
			nextPanel = true;
		if (!on)
			return;
		if (!swallow)
			for (size_t i = 0; i < 4; i++)
			{
				keys[i] = _pad.held(wayButtons[i]);
				if (_pad.pressed(wayButtons[i]) && GImGui->NavWindow)
				{
					press.frames = 1;
					press.way = ways[i];
					press.window = GImGui->NavWindow->ID;
					press.item = GImGui->NavId;
					press.scroll = GImGui->NavWindow->Scroll;
				}
			}
		keys[4] = _pad.held(padButton::a);
		keys[5] = _pad.held(padButton::b);
	}

	bool back()
	{
		if (!GImGui || !on)
			return false;
		//(ImGui closes lists for B, and stops typing or sliding, but it leaves questions open)
		if (GImGui->OpenPopupStack.Size > 0)
		{
			if (ImGui::GetTopMostPopupModal())
			{
				ImGui::ClosePopupToLevel(GImGui->OpenPopupStack.Size - 1, true);
				putAway();
			}
			return true;
		}
		if (GImGui->ActiveId != 0)
			return true;
		putAway();
		return true;
	}
}
