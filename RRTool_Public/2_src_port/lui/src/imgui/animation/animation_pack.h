//
// Created by n08i40k on 11.07.2024.
//

#ifndef ANIMATION_PACK_H
#define ANIMATION_PACK_H

#include <memory>

#include <range/v3/view/any_view.hpp>
#include <range/v3/numeric/accumulate.hpp>

#include <vector>

#include <unordered_map>

#include "sub/animation_with_progress.h"

namespace ani_gui {
class pack_flt final : public animation_with_progress<float> {
public:
	using AnimationT    = animation_with_progress;
	using AnimationPtrT = std::unique_ptr<AnimationT>;

private:
	std::vector<AnimationPtrT>             animations;
	std::unordered_map<AnimationT*, float> animation_multipliers;

	size_t animation_end{};

public:
	pack_flt(
		float                        speed,
		bool                         inverted,
		std::initializer_list<int>&& ratio,
		std::vector<AnimationPtrT>&& animation_ptrs);

	template <DerivedFromAnimationWithProgress<float>... T>
	static std::unique_ptr<pack_flt>
	from_ptrs(
		const float                  speed,
		const bool                   inverted,
		std::initializer_list<int>&& ratio,
		std::unique_ptr<T>&&...      animation_ptrs) {
		std::vector<AnimationPtrT> animations_;

		animations_.reserve(sizeof...(T));
		(animations_.emplace_back(dynamic_cast<AnimationT*>(animation_ptrs.release())), ...);

		return std::make_unique<pack_flt>(speed, inverted, std::move(ratio), std::move(animations_));
	}

	void
	set_inverted(
		bool inverted) override;

	void
	finish() override;

	void
	update(
		float delta_time) override;

	void
	reset() override;

	[[nodiscard]] ranges::any_view<const AnimationPtrT&>
	get_view(
		bool invert = false) const;

	[[nodiscard]] size_t
	finished_count() const;

	[[nodiscard]] bool
	is_finished() const override;

	[[nodiscard]] float
	get_progress() const override;

	[[nodiscard]] float
	get_progress_by_idx(
		size_t idx) const;

	[[nodiscard]] AnimationT&
	get_animation_by_idx(
		size_t idx) const;

	[[nodiscard]] bool
	is_started() const override;

	[[nodiscard]] size_t
	get_animation_end() const { return animation_end; }

	void
	set_animation_end(
		const size_t animation_end);
};
}

#endif //ANIMATION_PACK_H
