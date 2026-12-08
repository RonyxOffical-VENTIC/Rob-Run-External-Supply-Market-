#pragma once
#include <string>
#include <vector>
#include "imgui.h"
#include <dwmapi.h>

struct ID3D11ShaderResourceView;

inline constexpr int k_product_count = 2;
inline constexpr int k_banner_count = 5;	// banner texture slots

// Source size of data/banner.h, used for the cover crop.
inline constexpr float k_banner_width = 460.f;
inline constexpr float k_banner_height = 215.f;

class c_variables
{
public:
	struct
	{
		HWND hwnd;
		RECT rc;
	} winapi;

	struct
	{
		std::string name{ "SUPPLYWARE" };
		ImGuiWindowFlags flags{ ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground };
		ImVec2 size{ 960, 620 };

		ImVec2 padding{ 0, 0 };
		ImVec2 spacing{ 20, 20 };
		float border_size{ 0 };
		float shadow_size{ 0 };
		float rounding{ 4 };

		ID3D11ShaderResourceView* glow_texture[2];
		ID3D11ShaderResourceView* logo_texture;
		ImVec2 glow_size{ 320, 320 };
	} window;

	struct
	{
		ImFont* inter[10];
		ImFont* icons[7];
	} font;

	struct
	{
		std::string login{ "asdasd" };
		std::string password{ "12345678" };

		ImVec4 cross{ clr->title.cross };

		int current_stage{ 0 };
		int active_stage{ 0 };
		float stage_alpha{ 1 };

		float notify_alpha{ 0 };
		bool notify_condition{ false };
		bool notify_is_success{ false };
		std::string notify_message{};

		float loading_timer{ 0 };
		float injecting_timer{ 0 };
		bool auto_close{ false };

		char sign_in_login[128]{};
		char sign_in_password[128]{};
		bool remember_me{ false };

		char sign_up_login[128]{};
		char sign_up_password[128]{};
		char sign_up_repeat_password[128]{};

		// Shown on the products page once the sign in went through.
		std::string user{ "PastOwl" };

		int selected_product{ 0 };
		char license_key[128]{};

		ID3D11ShaderResourceView* product_banner_texture[k_banner_count];
	} gui;

	struct
	{
		std::string sign_in{ "Sign in" };
		std::string sign_up{ "Sign up" };
		std::string sign_in_hint{ "Enter your credentials to reach the library." };
		std::string sign_up_hint{ "Pick a login and a password to get started." };

		std::string dont_have_acc{ "No account yet?" };
		std::string have_acc{ "Already registered?" };

		std::string user_dont_found{ "Invalid login or password" };
		std::string reg_error{ "Registration error" };
		std::string reg_success{ "Registration success" };

		std::string checking{ "Please wait, account verification" };
		std::string injecting{ "Launched. Switch to the game." };
		std::string spoofed{ "Spoof completed. Sign in to Steam." };

		std::string remember{ "Remember me" };
		std::string auto_close{ "Auto-close after inject" };
		std::string license{ "License key (optional)" };

		std::string library{ "LIBRARY" };
		std::string status_label{ "STATUS" };
		std::string update_label{ "LAST UPDATE" };
		std::string expiry_label{ "EXPIRY" };
		std::string version_label{ "BUILD" };
		std::string launch{ "Launch" };
		std::string back{ "Back to Library" };
		std::string sign_out{ "Sign out" };

		std::string products[k_product_count]{ "RobRun External", "RobRun Spoofer" };
		std::string product_subtitle[k_product_count]{ "External Full Version", "HWID Spoofer" };
		std::string product_expiry[k_product_count]{ "Lifetime", "Lifetime" };
		std::string product_version[k_product_count]{ "1.4.0", "1.4.0" };
		std::string product_update[k_product_count]{ "07.12.2026", "07.12.2026" };
		bool product_online[k_product_count]{ true, true };

		std::string status_safe{ "Undetected" };
		std::string status_down{ "Maintenance" };

	} text;
};

inline c_variables* var = new c_variables();
