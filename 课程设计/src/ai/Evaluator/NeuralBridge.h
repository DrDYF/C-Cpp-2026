#pragma once

#ifdef GOMOKU_NEURAL_EXPORT
#define GOMOKU_NEURAL_API __declspec(dllexport)
#else
#define GOMOKU_NEURAL_API __declspec(dllimport)
#endif

struct NeuralHandle;
struct NeuralResult {
    int score;
    float win, loss, draw;
};


extern "C" {
GOMOKU_NEURAL_API NeuralHandle* gomoku_neural_open(const wchar_t* weights) noexcept;
GOMOKU_NEURAL_API void gomoku_neural_close(NeuralHandle* handle) noexcept;
GOMOKU_NEURAL_API int gomoku_neural_eval(NeuralHandle* handle,const unsigned char* history,
                                   unsigned n,NeuralResult* result) noexcept;
}
