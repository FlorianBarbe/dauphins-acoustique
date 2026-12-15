#pragma once
#include <array>
#include <vector>

namespace click_cnn {
inline constexpr int rate = 384000, width = 512, stride = 4, kernel = 17, filters = 8;
inline constexpr int hops = (width - kernel) / stride + 1;
inline constexpr int parameters = filters * (kernel + 2) + 1;
using Block = std::array<float, width>;
struct Example { Block audio; int label; };

void train_cuda(const std::vector<Example>& data, std::array<float, parameters>& weights);
}
