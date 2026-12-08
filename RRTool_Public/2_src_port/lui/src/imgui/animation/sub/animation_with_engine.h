//
// Created by n08i40k on 13.07.2024.
//

#ifndef ANIMATION_WITH_ENGINE_H
#define ANIMATION_WITH_ENGINE_H
#include <memory>

#include "animation_with_progress.h"

namespace ani_gui {
template <typename Vt, typename EngineVt>
class animation_with_engine : public animation_with_progress<Vt> {
public:
	using EngineT    = animation_with_progress<EngineVt>;
	using EnginePtrT = std::unique_ptr<EngineT>;

	using SelfT    = animation_with_progress<Vt>;
	using SelfPtrT = std::unique_ptr<SelfT>;

private:
	EnginePtrT engine_ptr;

public:
	explicit
	animation_with_engine(
		EnginePtrT&& engine_ptr) : SelfT(engine_ptr->get_speed(), engine_ptr->is_inverted())
		                         , engine_ptr(std::move(engine_ptr)) {}

	void
	update(
		const float delta_time) override { engine_ptr->update(delta_time); }

	void
	reset() override { engine_ptr->reset(); }

	[[nodiscard]] bool
	is_finished() const override { return engine_ptr->is_finished(); }

	[[nodiscard]] bool
	is_started() const override { return engine_ptr->is_started(); }

	void
	finish() override { engine_ptr->finish(); }

	void
	set_inverted(
		const bool inverted) override {
		SelfT::set_inverted(inverted);
		engine_ptr->set_inverted(inverted);
	}

	void
	set_speed(
		const float speed) override {
		SelfT::set_speed(speed);
		engine_ptr->set_speed(speed);
	}

	EngineT&
	get_engine() const { return *engine_ptr; }
};
}

#endif //ANIMATION_WITH_ENGINE_H
