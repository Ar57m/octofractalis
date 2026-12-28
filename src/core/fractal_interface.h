#pragma once

#include <cstdint>
#include <vector>
#include <cstdlib>
// #include <chrono>
#include <cstring>
#include <fstream>
#include <string>
#include <iomanip>
#include <functional>
#include <stdexcept>
#include <atomic>

#ifndef USE_CUDA
    #ifdef _OPENMP
    #include <omp.h>
    #endif

    #include "core/parser.h"
#endif







// class ManualTimer {
// public:
//     ManualTimer(std::string logPath) : m_logPath(std::move(logPath)) {}

//     // Start or restart the timer for a specific phase
//     void start(std::string taskName) {
//         m_taskName = std::move(taskName);
//         m_startTime = std::chrono::high_resolution_clock::now();
//     }

//     // Stop and write to the log immediately
//     void stop() {
//         auto endTime = std::chrono::high_resolution_clock::now();
        
//         auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(endTime - m_startTime).count();
//         double ms = duration / 1000000.0; // High precision conversion to milliseconds

//         std::ofstream logFile(m_logPath, std::ios_base::app);
//         if (logFile.is_open()) {
//             logFile << "[" << m_taskName << "] " 
//                     << std::fixed << std::setprecision(4) << ms << " ms" << std::endl;
//         }
//     }

// private:
//     std::string m_logPath;
//     std::string m_taskName;
//     std::chrono::time_point<std::chrono::high_resolution_clock> m_startTime;
// };









#ifndef USE_CUDA

struct EscapePixel {
    double norm=0;
    uint16_t iteration=0;
    bool notEscaped=false;
};

inline void update_output(uint8_t* output, const uint32_t* array_top_colors_outside, const uint32_t* array_top_colors_lake, const double temp,
                const uint16_t width, const uint16_t iteration, const uint16_t x, const uint16_t y,
                const bool& not_escaped, const int top_colors_outside, const int top_colors_lake, const bool lake, const bool lya) {

    const size_t index = (size_t(y) * width + x) * 4;
    uint32_t it = 0;
    if(std::isnan(temp)||temp<0){output[index]=255;output[index+1]=0;output[index+2]=255;output[index+3]=255;return;}
    const auto colorPosition=[&](double offset,int last){
        if(last<=0)return 0u;
        double f=std::isinf(temp)?1.0:double(temp)/(double(temp)+offset);
        if(!std::isfinite(f))f=0;
        return static_cast<unsigned>(std::clamp(std::round(f*last),0.0,double(last)));
    };
    
    if (not_escaped) {
        it = lake ? array_top_colors_lake[colorPosition(1.0,top_colors_lake)] : array_top_colors_lake[0];
    } else if (lya) {
        it = array_top_colors_outside[colorPosition(top_colors_outside / 10.0,top_colors_outside)];
    } else {
        it = array_top_colors_outside[iteration % std::max(1,top_colors_outside)];
    }

    output[index]     = static_cast<uint8_t>((it >> 16) & 0xFF); // R
    output[index + 1] = static_cast<uint8_t>((it >> 8) & 0xFF);  // G
    output[index + 2] = static_cast<uint8_t>(it & 0xFF);         // B
    output[index + 3] = 255;                                     // A
}





template <int Dim,class T=DefaultType>
inline void setHypercomplexValues(
    bool juliaset,
    Hypercomplex<Dim,T>& c,
    Hypercomplex<Dim,T>& z,
    const double* juliaset_c,
    double real_part,
    double imag_part,
    const double* z_initial)
{
    if (juliaset) {
        for (int i = 0; i < Dim; ++i) {
            c.v[i] = static_cast<T>(juliaset_c[i]);
        }
        
        z.v[0] = real_part;
        z.v[1] = imag_part;
        for (int i = 2; i < Dim; ++i) {
            z.v[i] = static_cast<T>(z_initial[i]);
        }
    } else {
        c.v[0] = real_part;
        c.v[1] = imag_part;
        for (int i = 2; i < Dim; ++i) {
            c.v[i] = static_cast<T>(juliaset_c[i]);
        }

        for (int i = 0; i < Dim; ++i) {
            z.v[i] = static_cast<T>(z_initial[i]);
        }
    }
}





#include "orbit_density.h"

template <int Dim,class T=DefaultType>
inline void runFractalCPU(
    uint8_t* output,
    const uint32_t* array_top_colors_outside,
    const uint32_t* array_top_colors_lake,
    const char* exp,
    size_t exp_size,
    uint16_t width, uint16_t height,
    uint16_t max_iter,
    double xmin, double ymin, double dx, double dy,
    const double* juliaset_c,
    double escape_radius,
    bool fast_mode, bool juliaset, bool lake, bool ignore_it, std::atomic<bool>& stopFlag,
    int top_colors_outside, int top_colors_lake,
    const double* z_initial,
    double* input_array,
    uint32_t array_size,uint32_t seed=1,EscapePixel* escapePixels=nullptr)
{
    using H = Hypercomplex<Dim,T>;

    // Constants
    H pi(3.14159265358979323846);
    H phi(1.61803398874989484820);
    H e(2.71828182845904523536);

    // Pre‑parse the expression (outside parallel region)
    // Variables that are updated per pixel: z, c, it, x, y
    // We'll point to dummy values during parse (nullptr), then rebind per thread.
    VariableEntry<Dim,H> baseVarEntries[] = {
        {"z",   nullptr},
        {"c",   nullptr},
        {"phi", const_cast<H*>(&phi)},
        {"pi",  const_cast<H*>(&pi)},
        {"e",   const_cast<H*>(&e)},
        {"it",  nullptr},
        {"y",   nullptr},
        {"x",   nullptr}
    };
    const size_t numVars = sizeof(baseVarEntries) / sizeof(baseVarEntries[0]);

    ArrayEntry arrEntries[] = {
        {"array", input_array, array_size}
    };
    const size_t numArrays = sizeof(arrEntries) / sizeof(arrEntries[0]);

    Parser<Dim,H> parser(exp, exp_size, baseVarEntries, numVars, arrEntries, numArrays);
    parser.parse();
    const Instruction<Dim,H>* globalBytecode = parser.getBytecode();
    const size_t bytecodeSize = parser.getBytecodeSize();

    if (bytecodeSize == 0) {
        throw std::invalid_argument("invalid escape expression");
    }

    // Outer Loop: Rows (y) - Optimized for OpenMP and cache locality
    #pragma omp parallel for schedule(dynamic)
    for (int y = 0; y < height; ++y) {
        // Atomic check hoisted to the outer loop. Checking once per row 
        // is incredibly fast and keeps thread cancellation responsive.
        if (stopFlag.load(std::memory_order_relaxed)) continue;

        H z, c, last_it_z;
        H it_quat(0.0);
        H x_quat(0.0);
        H y_quat(static_cast<T>(y));

        VariableEntry<Dim,H> threadVarEntries[] = {
            {"z",   &z},
            {"c",   &c},
            {"phi", const_cast<H*>(&phi)},
            {"pi",  const_cast<H*>(&pi)},
            {"e",   const_cast<H*>(&e)},
            {"it",  &it_quat},
            {"y",   &y_quat},
            {"x",   &x_quat}
        };

        // Inner Loop: Columns (x) - Continuous memory writing
        for (int x = 0; x < width; ++x) {
            x_quat = H(static_cast<T>(x));
            auto rng=orbitExpressionRNG((uint64_t(y)*width+x)^seed);

            setHypercomplexValues<Dim,T>(juliaset, c, z, juliaset_c,
                                    xmin + x * dx,
                                    ymin + y * dy,
                                    z_initial);

            uint16_t iteration = 0;
            T magSq = 0.0;
            bool escaped = false, invalid = false;


            while (!escaped && iteration < max_iter && !stopFlag.load(std::memory_order_relaxed)) {
                it_quat = H(static_cast<T>(iteration));
                
                const auto previousRng=rng.state;
                evaluateBytecode(last_it_z, globalBytecode, bytecodeSize,
                              threadVarEntries, arrEntries,&rng);

                bool same=fast_mode && rng.state==previousRng && std::equal(last_it_z.v,last_it_z.v+Dim,z.v);
                z = last_it_z;
                H::mag_squared(magSq, z);
                ++iteration;
                if(!std::isfinite(magSq)&&!z.finite()){invalid=true;break;}
                escaped=z.escapedRadius(escape_radius,magSq);
                if(same)break;
            }

            double norm=invalid?H::invalidValue():(!std::isfinite(magSq)||magSq<std::numeric_limits<T>::min()?H::mag(z):my_sqrt(magSq));
            if(escapePixels)escapePixels[size_t(y)*width+x]={norm,iteration,!escaped};
            update_output(output, array_top_colors_outside, array_top_colors_lake,norm,width,
                        iteration,x,y,ignore_it||!escaped,top_colors_outside,top_colors_lake,lake,false);
        }
    }
}
#endif







#ifdef _WIN32
    #define EXPORT __declspec(dllexport)
#else
    #define EXPORT
#endif














extern "C" {
    // Old cuda stuff may try to mess with it again much later
    void fractal_kernel_call(uint8_t* output, const int* array_top_colors_outside,
        const int* array_top_colors_lake, const char* exp, const size_t exp_size,
        const uint16_t width, const uint16_t height, const uint16_t max_iter,
        const DefaultType xmin, const DefaultType ymin, const DefaultType dx, const DefaultType dy,
        const double* juliaset_c, DefaultType escape_radius,
        const bool fast_mode, const bool juliaset, const bool lake,
        const int top_colors_outside, const int top_colors_lake,  const double* z_initial, double* input_array, const uint32_t array_size);
    
    void newton_kernel_call(uint8_t* output, const int* array_top_colors_outside, const int* array_top_colors_lake, const char* exp,
        const size_t exp_size, const uint16_t width, const uint16_t height, const uint16_t max_iter,
        const DefaultType xmin, const DefaultType ymin, const DefaultType dx, const DefaultType dy, const double* juliaset_c,
        const bool juliaset, const int top_colors_outside, const int top_colors_lake,
        const double* z_initial, const DefaultType newton_epsilon, double* input_array, const uint32_t array_size);


    EXPORT inline void fractal(uint8_t* output,
        const uint32_t* array_top_colors_outside,
        const uint32_t* array_top_colors_lake,
        const char* exp,
        const uint16_t width, const uint16_t height,
        const uint16_t max_iter,
        const double xmin, const double ymin,
        const double dx, const double dy,
        const double* juliaset_c,
        double escape_radius,
        const bool fast_mode, const bool juliaset,
        const bool lake, const bool ignore_it, std::atomic<bool>& stopFlag,
        int top_colors_outside,
        int top_colors_lake,
        const double* z_initial,
        double* input_array,
        const uint32_t array_size,
        const int mode)     // 2, 4, or 8
    {
        
        if (escape_radius == 0.0) escape_radius = 2.0;
        if(!std::isfinite(escape_radius)||escape_radius<0)throw std::invalid_argument("invalid escape radius");
#ifdef USE_CUDA
        escape_radius *= escape_radius;
#endif
        top_colors_outside -= 1;
        top_colors_lake -= 1;

        size_t exp_size = std::strlen(exp);


        #ifdef USE_CUDA
            // --- GPU Implementation ---
            fractal_kernel_call(output, array_top_colors_outside, array_top_colors_lake, exp, exp_size, width, height, max_iter, xmin, ymin, dx, dy, juliaset_c, escape_radius, fast_mode, juliaset, lake, top_colors_outside, top_colors_lake, z_initial, input_array, array_size);
        #else


        // Dispatch based on dimension
        switch (mode) {
            case 2:
                runFractalCPU<2>(output, array_top_colors_outside, array_top_colors_lake,
                                exp, exp_size, width, height, max_iter,
                                xmin, ymin, dx, dy, juliaset_c,
                                escape_radius, fast_mode, juliaset, lake, ignore_it, stopFlag,
                                top_colors_outside, top_colors_lake,
                                z_initial, input_array, array_size);
                break;
            case 4:
                runFractalCPU<4>(output, array_top_colors_outside, array_top_colors_lake,
                                exp, exp_size, width, height, max_iter,
                                xmin, ymin, dx, dy, juliaset_c,
                                escape_radius, fast_mode, juliaset, lake, ignore_it, stopFlag,
                                top_colors_outside, top_colors_lake,
                                z_initial, input_array, array_size);
                break;
            case 8:
                runFractalCPU<8>(output, array_top_colors_outside, array_top_colors_lake,
                                exp, exp_size, width, height, max_iter,
                                xmin, ymin, dx, dy, juliaset_c,
                                escape_radius, fast_mode, juliaset, lake, ignore_it, stopFlag,
                                top_colors_outside, top_colors_lake,
                                z_initial, input_array, array_size);
                break;
            default:
                 printf("Unsupported dimension: %d\n", mode);
                return;
        }

        #endif
    }


    EXPORT inline void newton(uint8_t* output, const int* array_top_colors_outside, const int* array_top_colors_lake, const char* exp,
                    const uint16_t width, const uint16_t height, const uint16_t max_iter,
                    const double xmin, const double xmax, const double ymin,
                    const double ymax, const double* juliaset_c,
                    const bool juliaset, const int top_colors_outside, const int top_colors_lake,
                    const double* z_initial, 
                    const double newton_epsilon, double* input_array, const uint32_t array_size) {



        size_t exp_size = strlen(exp);

        const double dx = (xmax - xmin) / width;
        const double dy = (ymax - ymin) / height;

        #ifdef USE_CUDA
            // --- GPU Implementation ---
            newton_kernel_call(output, array_top_colors_outside, array_top_colors_lake, exp, exp_size, width, height, max_iter, xmin, ymin, dx, dy, juliaset_c, juliaset, top_colors_outside, top_colors_lake, z_initial, newton_epsilon, input_array, array_size);
        #else
            // --- CPU Implementation using OpenMP ---

    
            
        #endif
    }
}


