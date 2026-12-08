//
// Created by n08i40k on 11.07.2024.
//

#include "animation_pack.h"

#include <cassert>
#include <range/v3/view/reverse.hpp>
#include <range/v3/view/take_exactly.hpp>
#include <range/v3/algorithm/all_of.hpp>

namespace ani_gui {
pack_flt::pack_flt(
	const float                  speed,
	const bool                   inverted,
	std::initializer_list<int>&& ratio,
	std::vector<AnimationPtrT>&&
	animation_ptrs): animation_with_progress(speed, false) {
	animations.swap(animation_ptrs);
	animation_end = animations.size();

	assert(ratio.size() != 0);
	assert(ratio.size() == animations.size());

	const auto sum_f = static_cast<float>(ranges::accumulate(ratio.begin(), ratio.end(), 0));

	size_t i{};
	for (auto& animation_ptr : animations) {
		const auto multiplier = static_cast<float>(ratio.begin()[i++]) / sum_f;

		animation_multipliers[animation_ptr.get()] = multiplier;
		animation_ptr->set_speed(animation_ptr->get_speed() / multiplier);
	}

	set_inverted(inverted);
}

void
pack_flt::set_inverted(
	const bool inverted) {
	if (inverted == is_inverted())
		return;

	animation::set_inverted(inverted);

	for (const auto& animation_ptr : animations)
		animation_ptr->set_inverted(!animation_ptr->is_inverted());
}

void
pack_flt::finish() {
	for (const auto& animation_ptr : animations)
		animation_ptr->finish();
}

void
pack_flt::update(
	float delta_time) {
	delta_time *= get_speed();

	for (auto        view = get_view(false);
	     const auto& animation_ptr : view) {
		if (animation_ptr->is_finished())
			continue;

		animation_ptr->update(delta_time);

		if (!animation_ptr->is_finished())
			break;
	}
}

void
pack_flt::reset() {
	for (const auto& animation_ptr : animations)
		animation_ptr->reset();
}

ranges::any_view<const pack_flt::AnimationPtrT&>
pack_flt::get_view(
	const bool invert) const {
	using AnyView = ranges::any_view<const std::unique_ptr<animation_with_progress>&>;

	auto view = animations
			| ranges::views::take_exactly(animation_end);
	return (is_inverted() ^ invert) == 0
	       ? AnyView(view | ranges::views::all)
	       : AnyView(view | ranges::views::reverse | ranges::views::all);
}

size_t
pack_flt::finished_count() const {
	size_t i{};
	for (auto        view = get_view();
	     const auto& animation_ptr : view) {
		if (!animation_ptr->is_finished())
			return i;
		++i;
	}

	return animations.size();
}

bool
pack_flt::is_finished() const {
	auto view = get_view(false);

	return ranges::all_of(
		view,
		[](
	const std::unique_ptr<animation_with_progress>& animation_ptr) {
			return animation_ptr->is_finished();
		});
}

float
pack_flt::get_progress() const {
	for (const auto& animation_ptr : get_view(false)) {
		if (animation_ptr->is_finished())
			continue;

		return animation_ptr->get_progress();
	}

	return get_view(true).begin()->get()->get_progress();
}

float
pack_flt::get_progress_by_idx(
	const size_t idx) const { return animations[idx]->get_progress(); }

pack_flt::AnimationT&
pack_flt::get_animation_by_idx(
	const size_t idx) const { return *animations[idx]; }

bool
pack_flt::is_started() const {
	if (is_inverted())
		return animations[animations.size() - 1]->is_started();
	return animations[0]->is_started();
}

void
pack_flt::set_animation_end(
	const size_t animation_end) {
	if (animation_end < this->animation_end) {
		for (size_t i{std::max(animation_end, 1LLU) - 1LLU}; i < this->animation_end; ++i)
			animations[i]->reset();
	}
	this->animation_end = animation_end;
}
}
