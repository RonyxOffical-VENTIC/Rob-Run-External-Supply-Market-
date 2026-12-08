//
// Created by n08i40k on 01.08.2024.
//

#ifndef ANIMATION_WITH_STATIC_ENGINE_H
#define ANIMATION_WITH_STATIC_ENGINE_H

#include <memory>

#include "animation_with_progress.h"
#include "../animation.h"

namespace ani_gui {
template <typename ProgressT, base_of_animation EngineT>
class animation_with_static_engine : public animation_with_progress<ProgressT> {
	const std::unique_ptr<EngineT> engine;

protected:
	explicit
	animation_with_static_engine(
		float                      speed,
		bool                       inverted,
		std::unique_ptr<EngineT>&& engine) : animation_with_progress<ProgressT>(speed, inverted)
		                                   , engine(std::move(engine)) {}

public:
	void
	update(
		float delta_time) override { engine->update(delta_time); }

	void
	reset() override { engine->reset(); }

	[[nodiscard]] bool
	is_finished() const override { return engine->is_finished(); }

	[[nodiscard]] bool
	is_started() const override { return engine->is_started(); }

	void
	set_speed(
		const float speed) override {
		animation::set_speed(speed);
		engine->set_speed(speed);
	}

	void
	set_inverted(
		const bool inverted) override {
		animation::set_inverted(inverted);
		engine->set_inverted(inverted);
	}

	void
	finish() override { engine->finish(); }
};
}

#endif //ANIMATION_WITH_STATIC_ENGINE_H
