//
// Created by n08i40k on 11.07.2024.
//

#ifndef ANIMATION_H
#define ANIMATION_H

#include <type_traits>

#include "memoryn.h"

namespace ani_gui {
class animation {
	float speed;
	bool  inverted;

	bool first_frame{true};
	bool queried{true};

protected:
	explicit
	animation(
		const float speed,
		const bool  inverted) : speed(speed)
		                     , inverted(inverted) {}

public:
	virtual ~animation() = default;

	virtual void
	update(
		float delta_time) = 0;

	virtual void
	reset() = 0;

	[[nodiscard]] virtual bool
	is_finished() const = 0;

	[[nodiscard]] virtual bool
	is_started() const = 0;

	[[nodiscard]] bool
	is_first_frame() const { return first_frame; }

	[[nodiscard]] float
	get_speed() const { return speed; }

	virtual void
	set_speed(
		const float speed) { this->speed = speed; }

	[[nodiscard]] bool
	is_queried() const { return queried; }

	void
	set_queried(
		const bool queried) { this->queried = queried; }

	[[nodiscard]] bool
	is_inverted() const { return inverted; }

	virtual void
	set_inverted(
		const bool inverted) { this->inverted = inverted; }

	virtual void
	finish() = 0;
};

template <class T>
concept base_of_animation = std::is_base_of_v<animation, T>;

template <class T>
concept base_of_animation_with_unque = std::is_base_of_v<animation, T> && std::is_base_of_v<stdn::enable_unique<T>, T>;
}

#endif //ANIMATION_H
