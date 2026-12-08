//
// Created by n08i40k on 31.07.2024.
//

#include "linear_with_target.h"

#include <algorithm>
#include <cassert>

namespace ani_gui::animations {
void
linear_with_target::update(
	const float delta_time) {
	if (progress > target)
		progress = std::max(progress - (get_speed() * delta_time), target);
	else if (progress < target)
		progress = std::min(progress + (get_speed() * delta_time), target);

	prev_finished = is_finished();
}

void
linear_with_target::reset() {
	// И что я блять сюда напишу?
}

bool
linear_with_target::is_finished() const { return progress == target; }

bool
linear_with_target::is_started() const { return prev_finished && !is_finished(); }

void
linear_with_target::finish() {
	progress      = target;
	prev_finished = true;
}

void
linear_with_target::set_target(
	const float target) {

	this->target = target;
}

void
linear_with_target::set_progress(
	const float progress) {
	assert(progress >= 0.F);
	assert(progress <= 1.F);

	this->progress = progress;
}
}
