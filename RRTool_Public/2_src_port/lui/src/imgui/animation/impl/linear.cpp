//
// Created by n08i40k on 12.07.2024.
//

#include "linear.h"
#include <algorithm>

namespace ani_gui::animations {
linear::linear(
	const float speed,
	const bool  inverted): animation_with_progress(speed, inverted) {
	if (inverted)
		progress = 1.F;
}

float
linear::get_progress() const { return progress; }

void
linear::update(
	const float delta_time) {
	if (is_finished())
		return;

	float x = delta_time * get_speed();
	if (is_inverted())
		x *= -1;

	progress = std::min(std::max(0.F, progress + x), 1.F);
}

void
linear::reset() {
	progress = is_inverted()
	           ? 1.F
	           : 0.F;
}

bool
linear::is_finished() const {
	return progress == (is_inverted()
	                    ? 0.F
	                    : 1.F);
}

void
linear::finish() {
	progress = is_inverted()
	           ? 0.F
	           : 1.F;
}

bool
linear::is_started() const {
	return progress == (is_inverted()
	                    ? 1.F
	                    : 0.F);
}
}

// Animations
