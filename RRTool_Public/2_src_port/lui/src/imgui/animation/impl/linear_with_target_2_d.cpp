//
// Created by n08i40k on 01.08.2024.
//

#include "linear_with_target_2_d.h"

namespace ani_gui::animations {
void
linear_with_target_2d::update(
	const float delta_time) {
	if (is_finished())
		return;

	const float current_distance = progress.distance(target);
	const float increment        = delta_time * get_speed();

	const float new_distance = current_distance - increment;

	if (new_distance <= 0.F) {
		progress = target;
		return;
	}

	const float scale = (current_distance - new_distance) / current_distance;
	progress += (target - progress) * scale;
}

void
linear_with_target_2d::reset() { progress = {0, 0}; }

bool
linear_with_target_2d::is_finished() const { return progress == target; }

bool
linear_with_target_2d::is_started() const { return is_first_frame(); }

void
linear_with_target_2d::finish() { progress = target; }

vector2f
linear_with_target_2d::get_progress() const { return progress; }
}
