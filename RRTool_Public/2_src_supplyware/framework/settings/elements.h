#pragma once
#include <string>
#include "imgui.h"

class c_elements
{
public:
	// One radius, one stroke weight, one padding step: the whole loader is built
	// out of these so nothing drifts between pages.
	float radius{ 4.f };
	float stroke{ 1.f };
	float pad{ 18.f };

	struct
	{
		float height{ 64.f };
		float padding{ 40.f };
		float logo{ 24.f };
	} title;

	// Everything below is a minimum or a ratio, never a final position.
	// The stages derive their real geometry from the live window size.
	struct
	{
		float width{ 380.f };
		float field_height{ 42.f };
		float field_gap{ 14.f };
	} form;

	struct
	{
		float list_min_width{ 232.f };
		float list_max_width{ 300.f };
		float list_ratio{ 0.3f };
		float row_height{ 56.f };
		float row_gap{ 6.f };
		float hero_min{ 96.f };
		float tile_height{ 58.f };
		float action_height{ 44.f };
		float account_height{ 56.f };
	} library;
};

inline c_elements* elements = new c_elements();
