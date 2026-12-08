//
// Created by n08i40k on 01.08.2024.
//

#ifndef LINEAR_WITH_TARGET_2_D_H
#define LINEAR_WITH_TARGET_2_D_H
#include "memoryn.h"
#include "imgui/animation/sub/animation_with_progress.h"
#include "math/vector2.h"

namespace ani_gui::animations {
class linear_with_target_2d final : public animation_with_progress<vector2f>,
                                    public stdn::enable_unique<linear_with_target_2d> {
	vector2f target;
	vector2f progress;

public:
	linear_with_target_2d(
		const vector2f&& target,
		const float      speed,
		const bool       inverted) : animation_with_progress(speed, inverted)
		                           , target(target)
		                           , progress(target) {}

	void
	update(
		float delta_time) override;

	void
	reset() override;

	[[nodiscard]] bool
	is_finished() const override;

	[[nodiscard]] bool
	is_started() const override;

	void
	finish() override;

	[[nodiscard]] vector2f
	get_progress() const override;

	[[nodiscard]] const vector2f&
	get_target() const { return target; }

	void
	set_target(
		vector2f target) { this->target = std::move(target); }
};
}

#endif //LINEAR_WITH_TARGET_2_D_H
