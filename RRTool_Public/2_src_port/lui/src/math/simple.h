//
// Created by n08i40k on 03.07.2024.
//

#ifndef SIMPLE_H
#define SIMPLE_H

#include <cmath>

template<typename T>
T
chunks(T size,
       T chunk_size) { return static_cast<T>(std::ceil(static_cast<float>(size) / static_cast<float>(chunk_size))); }

#endif //SIMPLE_H
