//
// Created by n08i40k on 05.07.2024.
//


#include "../src/imgui/animation/impl/color.h"
#include "../src/math/color.h"

uint32_t
lerp_color(
	const uint32_t c1,
	const uint32_t c2,
	const float    progress) {
	const auto c1_r = static_cast<int32_t>(c1) & 0xFF;
	const auto c2_r = static_cast<int32_t>(c2) & 0xFF;

	const auto c1_g = static_cast<int32_t>(c1 >> 8) & 0xFF;
	const auto c2_g = static_cast<int32_t>(c2 >> 8) & 0xFF;

	const auto c1_b = static_cast<int32_t>(c1 >> 16) & 0xFF;
	const auto c2_b = static_cast<int32_t>(c2 >> 16) & 0xFF;

	const auto c1_a = static_cast<int32_t>(c1 >> 24);
	const auto c2_a = static_cast<int32_t>(c2 >> 24);

	const uint32_t c3_r = c1_r + static_cast<uint32_t>(static_cast<float>(c2_r - c1_r) * progress);
	const uint32_t c3_g = c1_g + static_cast<uint32_t>(static_cast<float>(c2_g - c1_g) * progress);
	const uint32_t c3_b = c1_b + static_cast<uint32_t>(static_cast<float>(c2_b - c1_b) * progress);
	const uint32_t c3_a = c1_a + static_cast<uint32_t>(static_cast<float>(c2_a - c1_a) * progress);

	return (c3_r << 0) | (c3_g << 8) | (c3_b << 16) | (c3_a << 24);
}
