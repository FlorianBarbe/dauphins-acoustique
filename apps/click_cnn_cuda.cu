#include "click_cnn_cuda.hpp"
#include <cuda_runtime.h>
#include <algorithm>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>

namespace click_cnn {
namespace {
constexpr int pitch = kernel + 2;

void check(cudaError_t code, const char* operation) {
    if (code != cudaSuccess)
        throw std::runtime_error(std::string(operation) + " : " + cudaGetErrorString(code));
}

template<class T> struct DeviceBuffer {
    T* pointer = nullptr;
    explicit DeviceBuffer(size_t count) {
        check(cudaMalloc(reinterpret_cast<void**>(&pointer), count * sizeof(T)), "cudaMalloc");
    }
    ~DeviceBuffer() { cudaFree(pointer); }
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
};

__global__ void accumulate(const float* audio, const int* labels, const int* order,
                           int start, const float* weights, float* gradient) {
    const int example = order[start + blockIdx.x];
    const int filter = threadIdx.x;
    const float* x = audio + example * width;
    const int base = filter * pitch;
    __shared__ float contributions[filters];
    __shared__ float delta;
    float peak = 0.f;
    int position = -1;
    for (int t = 0; t < hops; ++t) {
        float value = weights[base + kernel];
        for (int k = 0; k < kernel; ++k)
            value += weights[base + k] * x[t * stride + k];
        if (value > peak) {
            peak = value;
            position = t * stride;
        }
    }
    contributions[filter] = peak * weights[base + kernel + 1];
    __syncthreads();
    if (filter == 0) {
        float score = weights[parameters - 1];
        for (float v : contributions) score += v;
        delta = 1.f / (1.f + expf(-fminf(30.f, fmaxf(-30.f, score)))) - labels[example];
        atomicAdd(gradient + parameters - 1, delta);
    }
    __syncthreads();
    atomicAdd(gradient + base + kernel + 1, delta * peak);
    if (position >= 0) {
        const float upstream = delta * weights[base + kernel + 1];
        atomicAdd(gradient + base + kernel, upstream);
        for (int k = 0; k < kernel; ++k)
            atomicAdd(gradient + base + k, upstream * x[position + k]);
    }
}

__global__ void update(float* weights, const float* gradient, float rate_per_example) {
    const int i = threadIdx.x;
    if (i < parameters) weights[i] -= rate_per_example * gradient[i];
}
}

void train_cuda(const std::vector<Example>& data, std::array<float, parameters>& weights) {
    int devices = 0;
    check(cudaGetDeviceCount(&devices), "Initialisation CUDA");
    if (devices == 0) throw std::runtime_error("Aucun GPU CUDA disponible");

    const int size = static_cast<int>(data.size());
    std::vector<float> audio;
    audio.reserve(data.size() * width);
    std::vector<int> labels, order(data.size());
    labels.reserve(data.size());
    for (const auto& e : data) {
        audio.insert(audio.end(), e.audio.begin(), e.audio.end());
        labels.push_back(e.label);
    }
    std::iota(order.begin(), order.end(), 0);

    DeviceBuffer<float> samples(audio.size()), coefficients(parameters), gradient(parameters);
    DeviceBuffer<int> targets(labels.size()), indices(order.size());
    check(cudaMemcpy(samples.pointer, audio.data(), audio.size() * sizeof(float), cudaMemcpyHostToDevice), "Copie audio");
    check(cudaMemcpy(targets.pointer, labels.data(), labels.size() * sizeof(int), cudaMemcpyHostToDevice), "Copie étiquettes");
    check(cudaMemcpy(coefficients.pointer, weights.data(), parameters * sizeof(float), cudaMemcpyHostToDevice), "Copie poids");
    std::mt19937 rng(42);
    constexpr int batch = 32;
    constexpr float learning_rate = .03f;
    for (int epoch = 0; epoch < 100; ++epoch) {
        std::shuffle(order.begin(), order.end(), rng);
        check(cudaMemcpy(indices.pointer, order.data(), order.size() * sizeof(int), cudaMemcpyHostToDevice), "Copie ordre");
        for (int start = 0; start < size; start += batch) {
            const int count = std::min(batch, size - start);
            check(cudaMemset(gradient.pointer, 0, parameters * sizeof(float)), "Effacement gradient");
            accumulate<<<count, filters>>>(samples.pointer, targets.pointer, indices.pointer,
                                           start, coefficients.pointer, gradient.pointer);
            check(cudaGetLastError(), "Calcul gradient CUDA");
            update<<<1, parameters>>>(coefficients.pointer, gradient.pointer, learning_rate / count);
            check(cudaGetLastError(), "Mise à jour CUDA");
        }
    }
    check(cudaMemcpy(weights.data(), coefficients.pointer, parameters * sizeof(float), cudaMemcpyDeviceToHost), "Récupération poids");
}
}
