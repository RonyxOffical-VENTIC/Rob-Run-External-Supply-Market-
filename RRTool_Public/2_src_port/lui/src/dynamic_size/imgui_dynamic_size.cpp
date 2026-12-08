//
// Created by n08i40k on 08.04.2024.
//

#include "imgui_dynamic_size.h"

#include <algorithm>
#include <excpt.h>
#include <imgui.h>

#include "backends/imgui_impl_dx11.h"

#include "fonts/icomoon_font.h"
#include "fonts/Font.h"

#include <mutex>

#include "fonts/jetbrains_mono_font.h"

namespace {
ImGuiStyle default_style;

float previous_x = 1920;
}

float ImguiDynamicSize::current_scale_factor = 1.F;

#ifdef USE_N08I40K_CHECKS
void
size_assert_(const char* p_expression,
             const char* p_file,
             const uint32_t line,
             const void* p_data) {
	printf("[[[ Assertion Failed ]]]\n\n\n"
	       "Уберёшь проверки = ляжешь с отравлением ещё раз!\n"
	       "Эта ошибка означает, что мои расчёты размеров в меню полетели к хуям.\n"
	       "Если ты что-то меняешь, по закомментируй второй по счёту дефайн в хедере.\n"
	       "Но сами проверки (данные в них) меняй ТОЛЬКО если это релиз (ну типа).\n\n\n"
	       "Expression: %s\n"
	       "File: %s:%u\n",
	       p_expression,
	       p_file,
	       line);

	printf("Variable:\n");

	__try {
		printf("ptr - %p\n", p_data);

		printf("int8_t - %c\n", *static_cast<const char*>(p_data));
		printf("uint8_t - %hhu\n", *static_cast<const unsigned char*>(p_data));

		printf("int16_t - %hd\n", *static_cast<const short*>(p_data));
		printf("uint16_t - %hu\n", *static_cast<const unsigned short*>(p_data));


		printf("int32_t - %d\n", *static_cast<const int*>(p_data));
		printf("uint32_t - %u\n", *static_cast<const unsigned int*>(p_data));
		printf("float - %f\n", *static_cast<const float*>(p_data));


		printf("int64_t - %d\n", *static_cast<const int*>(p_data));
		printf("uint64_t - %u\n", *static_cast<const unsigned int*>(p_data));
		printf("double - %lf\n", *static_cast<const double*>(p_data));

	} __except(EXCEPTION_CONTINUE_EXECUTION) {}

	__debugbreak();
}
#endif

float
ImguiDynamicSize::calculate_scale_factor() {

	float x = ImGui::GetMainViewport()->Size.x;

	return std::min(2.F, std::max(1.F, x / 1920.F));
}

namespace {
void
ScaleAllSizes(const float scale_factor) {
	auto& style = ImGui::GetStyle();

	style.WindowPadding = style.WindowPadding * scale_factor;
	style.WindowRounding = style.WindowRounding * scale_factor;
	style.WindowMinSize = style.WindowMinSize * scale_factor;
	style.ChildRounding = style.ChildRounding * scale_factor;
	style.PopupRounding = style.PopupRounding * scale_factor;
	style.FramePadding = style.FramePadding * scale_factor;
	style.FrameRounding = style.FrameRounding * scale_factor;
	style.ItemSpacing = style.ItemSpacing * scale_factor;
	style.ItemInnerSpacing = style.ItemInnerSpacing * scale_factor;
	style.CellPadding = style.CellPadding * scale_factor;
	style.TouchExtraPadding = style.TouchExtraPadding * scale_factor;
	style.IndentSpacing = style.IndentSpacing * scale_factor;
	style.ColumnsMinSpacing = style.ColumnsMinSpacing * scale_factor;
	style.ScrollbarSize = style.ScrollbarSize * scale_factor;
	style.ScrollbarRounding = style.ScrollbarRounding * scale_factor;
	style.GrabMinSize = style.GrabMinSize * scale_factor;
	style.GrabRounding = style.GrabRounding * scale_factor;
	style.LogSliderDeadzone = style.LogSliderDeadzone * scale_factor;
	style.TabRounding = style.TabRounding * scale_factor;
	style.TabMinWidthForCloseButton = style.TabMinWidthForCloseButton != FLT_MAX
		                                  ? style.TabMinWidthForCloseButton * scale_factor
		                                  : FLT_MAX;
	style.SeparatorTextPadding = style.SeparatorTextPadding * scale_factor;
	style.DisplayWindowPadding = style.DisplayWindowPadding * scale_factor;
	style.DisplaySafeAreaPadding = style.DisplaySafeAreaPadding * scale_factor;
	style.MouseCursorScale = style.MouseCursorScale * scale_factor;
}
}

void
ImguiDynamicSize::scale_style() {
	static std::once_flag set_default_style{};
	std::call_once(set_default_style, [] { default_style = ImGui::GetStyle(); });

	ImGui::GetStyle() = default_style;
	ScaleAllSizes(current_scale_factor);
}

namespace {
bool font_modified = false;
}

void
ImguiDynamicSize::scale_font() {
	const auto& io = ImGui::GetIO();
	ImFontConfig fontConfig;
	fontConfig.OversampleH = 1; //or 2 is the same
	fontConfig.OversampleV = 1;
	fontConfig.PixelSnapH = true;
	fontConfig.FontBuilderFlags = 0;

	const auto font_size = 20.F * current_scale_factor;

	io.Fonts->Clear();

    const auto *main_font = io.Fonts->AddFontFromMemoryCompressedBase85TTF(LexendDeca_Regular_compressed_data_base85, font_size, &fontConfig, io.Fonts->GetGlyphRangesCyrillic());

    assert(main_font != nullptr);

    static ImWchar icomoon_ranges[] = {0x1, 0xEFFF, 0};

    static ImFontConfig icomoon_config;
    icomoon_config.OversampleH = icomoon_config.OversampleV = 1;
    icomoon_config.MergeMode = true;
    icomoon_config.GlyphOffset.y = 2.5f;
    
    io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85,
                                                   font_size,
                                                   &icomoon_config,
                                                   icomoon_ranges);

    for (int i = 0; i < font_types.size(); ++i) {
        for (int j = 0; j < font_sizes.size(); ++j) {

            if (font_types[i] == "bold")
                bold_fonts[j] = io.Fonts->AddFontFromMemoryCompressedBase85TTF(LexendDeca_Bold_compressed_data_base85, font_sizes[j] * current_scale_factor, &fontConfig, io.Fonts->GetGlyphRangesCyrillic());

            if (font_types[i] == "semibold")
                semibold_fonts[j] = io.Fonts->AddFontFromMemoryCompressedBase85TTF(LexendDeca_Semibold_compressed_data_base85, font_sizes[j] * current_scale_factor, &fontConfig, io.Fonts->GetGlyphRangesCyrillic());

            if (font_types[i] == "medium")
                medium_fonts[j] = io.Fonts->AddFontFromMemoryCompressedBase85TTF(LexendDeca_Medium_compressed_data_base85, font_sizes[j] * current_scale_factor, &fontConfig, io.Fonts->GetGlyphRangesCyrillic());

            if (font_types[i] == "regular")
                regular_fonts[j] = io.Fonts->AddFontFromMemoryCompressedBase85TTF(LexendDeca_Regular_compressed_data_base85, font_sizes[j] * current_scale_factor, &fontConfig, io.Fonts->GetGlyphRangesCyrillic());

            static ImWchar icomoon_ranges[] = {0x1, 0xEFFF, 0};
            static ImFontConfig icomoon_config;
            icomoon_config.OversampleH = icomoon_config.OversampleV = 1;
            icomoon_config.MergeMode = true;
            
        	icomoon_config.GlyphOffset.y = 1.65f * ( current_scale_factor + 0.2f);
            io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85,
                                                           font_sizes[j] * ( current_scale_factor + 0.2f),
                                                           &icomoon_config,
                                                           icomoon_ranges);
        }
    }


    ImGui::GetIO().Fonts->Build();

    ImGui_ImplDX11_InvalidateDeviceObjects();

    // delete p_old_font;

    font_modified = true;
}

void
ImguiDynamicSize::scale_imgui() {
	const float current_x = ImGui::GetMainViewport()->Size.x;
	if (current_x == previous_x)
		return;
	previous_x = current_x;

	current_scale_factor = calculate_scale_factor();

	scale_style();
	scale_font();
}

std::vector<std::string> ImguiDynamicSize::font_types = {"regular", "semibold", "medium", "bold", "black"};
std::vector<float> ImguiDynamicSize::font_sizes = {11.0f, 13.0f, 15.0f, 17.f, 19.0f, 21.f, 24.0f, 26.0f, 38.0f,
													 48.0f, 80};

