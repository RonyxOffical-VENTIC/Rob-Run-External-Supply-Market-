//
// Created by n08i40k on 11.07.2024.
//

#ifndef ANIMATION_MANAGER_NEW_H
#define ANIMATION_MANAGER_NEW_H

#include <memory>

#include "./imgui/animation/animation.h"

// ReSharper disable once CppInconsistentNaming
struct ImGuiWindow;

namespace ani_gui {
uint32_t
calculate_animation_hash(
	uint32_t    animation_name_hash,
	uint32_t    imgui_item_id = 0,
	const void* window        = nullptr);

void
next_animation_frame();

bool
is_animation_exists(
	uint32_t hash);

void
add_animation(
	uint32_t                     hash,
	std::unique_ptr<animation>&& animation_ptr);

animation&
get_animation(
	uint32_t hash);

template <base_of_animation T>
T&
get_animation(
	const uint32_t hash) { return *reinterpret_cast<T*>(&get_animation(hash)); }

template <base_of_animation T>
	requires (!std::is_same_v<T, animation>)
void
add_animation(
	const uint32_t       hash,
	std::unique_ptr<T>&& animation_impl_ptr) {
	std::unique_ptr<animation> animation_base_ptr{dynamic_cast<animation*>(animation_impl_ptr.release())};
	add_animation(hash, std::move(animation_base_ptr));
}

template <base_of_animation_with_unque T, typename... Args>
	requires std::constructible_from<T, Args...>
void
add_animation(
	const uint32_t hash,
	Args&&...      args) { add_animation<T>(hash, T::unique(std::forward<Args>(args)...)); }
}

#endif //ANIMATION_MANAGER_NEW_H
