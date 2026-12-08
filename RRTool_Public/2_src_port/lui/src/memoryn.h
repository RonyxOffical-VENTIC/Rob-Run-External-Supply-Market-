//
// Created by n08i40k on 31.07.2024.
//

#ifndef MEMORYN_H
#define MEMORYN_H
#include <memory>

namespace stdn {
template <class T>
class enable_unique {
public:
	template <class... Args>
		requires std::constructible_from<T, Args...>
	static std::unique_ptr<T>
	unique(
		Args&&... args) { return std::unique_ptr<T>(new T(std::forward<Args>(args)...)); }
};
}

#endif //MEMORYN_H
