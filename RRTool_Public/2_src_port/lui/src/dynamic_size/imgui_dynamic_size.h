//
// Created by n08i40k on 08.04.2024.
//

#ifndef IMGUI_DYNAMIC_SIZE_H
#define IMGUI_DYNAMIC_SIZE_H
#include <cstdint>

#include <imgui.h>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>

enum DynamicFont: size_t {
	DYNAMIC_FONT_MAIN = 0,
	DYNAMIC_FONT_MONO_CIRCLE,
	DYNAMIC_FONT_DESCRIPTION,
	DYNAMIC_FONT_TITLE,
	DYNAMIC_FONT_MONO
};

class ImguiDynamicSize {
	static float current_scale_factor;

	static float
	calculate_scale_factor();
	static void
	scale_style();
	static void
	scale_font();

public:

	static void
	scale_imgui();

	inline static ImFont* bold_fonts[10];
	inline static ImFont* semibold_fonts[10];
	inline static ImFont* regular_fonts[10];
	inline static ImFont* medium_fonts[10];

	static std::vector<float> font_sizes;
	static std::vector<std::string> font_types;

	static float
	get_current_scale_factor() { return current_scale_factor; }
};

#endif //IMGUI_DYNAMIC_SIZE_H
