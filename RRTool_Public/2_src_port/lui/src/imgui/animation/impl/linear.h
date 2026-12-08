//
// Created by n08i40k on 12.07.2024.
//

#ifndef LINEAR_H
#define LINEAR_H

#include "memoryn.h"
#include "imgui/animation/sub/animation_with_progress.h"

namespace ani_gui::animations {
class linear final : public animation_with_progress<float>, public stdn::enable_unique<linear> {
	float progress{};

public:
	linear(
		float speed,
		bool  inverted);

	[[nodiscard]] float
	get_progress() const override;

	void
	update(
		float delta_time) override;

	void
	reset() override;

	[[nodiscard]] bool
	is_finished() const override;

	void
	finish() override;

	[[nodiscard]] bool
	is_started() const override;
};
}

// Animations

#endif //LINEAR_H
