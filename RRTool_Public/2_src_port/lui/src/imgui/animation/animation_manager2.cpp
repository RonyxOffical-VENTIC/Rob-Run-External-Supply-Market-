//
// Created by n08i40k on 11.07.2024.
//

#include <animation_manager2.h>
#include <animation_manager.h>

#include <memory>
#include <unordered_map>

#include "imgui_internal.h"

namespace {
std::unordered_map<uint32_t, std::unique_ptr<ani_gui::animation> > g_animations;
}

uint32_t
ani_gui::calculate_animation_hash(
	const uint32_t animation_name_hash,
	const uint32_t imgui_item_id,
	const void*    window) {
	uint32_t result_hash = animation_name_hash ^ imgui_item_id;

	if (window == nullptr)
		window = ImGui::GetCurrentWindow();

	const auto pointer_address = reinterpret_cast<uintptr_t>(window);

#ifdef _WIN64
	const auto* const p_address_part = reinterpret_cast<const uint32_t*>(&pointer_address);
	result_hash ^= p_address_part[0] ^ p_address_part[1];
#else
	result_hash ^= pointer_address;
#endif

	return result_hash;
}

void
ani_gui::next_animation_frame() {
	const float delta_time = ImGui::GetIO().DeltaTime;

	std::erase_if(
		g_animations,
		[delta_time](
	const std::pair<const uint32_t, std::unique_ptr<animation> >& pair) {
			const auto& animation_ptr = pair.second;

			if (!animation_ptr->is_queried())
				return true;

			animation_ptr->update(delta_time);
			animation_ptr->set_queried(false);

			return false;
		});
}

bool
ani_gui::is_animation_exists(
	const uint32_t hash) { return g_animations.contains(hash); }

void
ani_gui::add_animation(
	const uint32_t               hash,
	std::unique_ptr<animation>&& animation_ptr) {
	assert(!g_animations.contains(hash));

	g_animations.emplace(hash, std::move(animation_ptr));
}

ani_gui::animation&
ani_gui::get_animation(
	const uint32_t hash) {
	assert(is_animation_exists(hash));

	auto& animation = *g_animations[hash];
	animation.set_queried(true);

	return animation;
}
