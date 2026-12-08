//
// Created by n08i40k on 12.07.2024.
//

#ifndef ANIMATION_FLOAT_H
#define ANIMATION_FLOAT_H
#include "imgui/animation/animation.h"

namespace ani_gui {
template <typename Vt>
class animation_with_progress : public animation {
public:
	animation_with_progress(
		const float speed,
		const bool  inverted) : animation(speed, inverted) {}

	[[nodiscard]] virtual Vt
	get_progress() const = 0;
};

template <class T, typename Vt>
concept DerivedFromAnimationWithProgress = std::is_base_of_v<animation_with_progress<Vt>, T>;
}

#endif //ANIMATION_FLOAT_H
