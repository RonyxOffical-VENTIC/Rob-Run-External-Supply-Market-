//
// Created by n08i40k on 12.07.2024.
//

#ifndef CUBICBEIZER_H
#define CUBICBEIZER_H

#include "memoryn.h"
#include "UnitBezier.h"
#include "imgui/animation/sub/animation_with_engine.h"

// ReSharper disable once CppInconsistentNaming
struct ImVec4;

namespace ani_gui::animations {
class cubic_bezier final : public animation_with_engine<float, float>, public stdn::enable_unique<cubic_bezier> {
	WebCore::UnitBezier unit_bezier;

public:
	cubic_bezier(
		EnginePtrT&&  engine_ptr,
		const ImVec4& points);

	[[nodiscard]] float
	get_progress() const override;

	void
	set_points(
		const ImVec4& points);
};
}

#endif //CUBICBEIZER_H
