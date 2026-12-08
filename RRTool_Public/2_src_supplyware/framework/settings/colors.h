#pragma once
#include "imgui.h"

class c_colors
{
public:

	// SupplyWare palette, sampled from the brand mark in data/images.h. The
	// neutrals are the original ladder: window, panel, inset, hover.
	ImColor accent{ 18, 142, 248 };			// #128EF8 - mark body
	ImColor accent_deep{ 18, 102, 243 };	// #1266F3 - darkest ring
	ImColor accent_light{ 24, 186, 253 };	// #18BAFD - highlight

	struct
	{
		ImColor background{ 19, 19, 22 };
		ImColor glow{ 22, 34, 58 };
	} window;

	struct
	{
		ImColor label{ 255, 255, 255 };
		ImColor cross{ 255, 255, 255 };
	} title;

	struct
	{
		ImColor text{ 255, 255, 255 };
		ImColor description{ 114, 114, 127 };
		ImColor dim{ 92, 92, 104 };
		ImColor line{ 34, 34, 42 };
	} content;

	struct
	{
		ImColor error{ 255, 77, 77 };
		ImColor success{ 101, 255, 77 };
	} notify;

	struct
	{
		ImColor text{ 255, 255, 255 };
		ImColor text_inactive{ 114, 114, 127 };
		ImColor stroke{ 34, 34, 42 };
	} textfield;

	struct
	{
		ImColor text{ 255, 255, 255 };
		ImColor glow{ 255, 255, 255 };

		ImColor backgroud{ 34, 34, 42 };
	} button;

	struct
	{
		ImColor background{ 24, 24, 29 };
		ImColor background_hovered{ 30, 30, 37 };
		ImColor inset{ 19, 19, 23 };
		ImColor stroke{ 34, 34, 42 };
		ImColor stroke_strong{ 44, 44, 54 };
		ImColor shade{ 10, 10, 13 };
	} panel;

	struct
	{
		ImColor track{ 34, 34, 42 };
		ImColor knob{ 255, 255, 255 };
	} toggle;
};

inline c_colors* clr = new c_colors();
