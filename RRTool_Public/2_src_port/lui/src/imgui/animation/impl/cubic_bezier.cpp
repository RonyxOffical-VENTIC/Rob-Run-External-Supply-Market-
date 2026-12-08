//
// Created by n08i40k on 12.07.2024.
//

#include "cubic_bezier.h"
#include "imgui.h"

ani_gui::animations::cubic_bezier::cubic_bezier(EnginePtrT&& engine_ptr,
                                            const ImVec4& points): animation_with_engine(std::move(engine_ptr))
                                                                 , unit_bezier(
	                                                                 points.x,
	                                                                 points.y,
	                                                                 points.z,
	                                                                 points.w) {}

float
ani_gui::animations::cubic_bezier::get_progress() const {
	return static_cast<float>(
		unit_bezier.solve(
			get_engine().get_progress(),
			WebCore::UnitBezier::kBezierEpsilon));
}

void
ani_gui::animations::cubic_bezier::set_points(const ImVec4& points) {
	unit_bezier = WebCore::UnitBezier(points.x, points.y, points.z, points.w);
}
