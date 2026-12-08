//
// Created by n08i40k on 31.07.2024.
//

#ifndef LINEAR_WITH_TARGET_H
#define LINEAR_WITH_TARGET_H

#include "memoryn.h"
#include "imgui/animation/sub/animation_with_progress.h"

namespace ani_gui::animations {
class linear_with_target final : public animation_with_progress<float>, public stdn::enable_unique<linear_with_target> {
	float target{};
	float progress{};

	bool prev_finished{true};

public:
	explicit
	linear_with_target(
		const float target,
		const float speed = 1.F) : animation_with_progress(speed, false)
		                         , progress(target) { set_target(target); }

	void
	update(
		float delta_time) override;

	void
	reset() override;

	[[nodiscard]] bool
	is_started() const override;

	[[nodiscard]] bool
	is_finished() const override;

	void
	finish() override;

	[[nodiscard]] float
	get_target() const { return target; }

	void
	set_target(
		float target);

	[[nodiscard]] float
	get_progress() const override { return progress; }

	void
	set_progress(
		float progress);
};
} // AniGui::Animations

#endif //LINEAR_WITH_TARGET_H
