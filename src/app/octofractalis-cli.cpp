#include <csignal>
#include "resource_paths.h"

#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include "core/fractal_interface.h"

const char* APP_VERSION = "v0.8.1";

RuntimeState g_runtime;
AppState state;

static std::atomic<bool> g_stop(false);

// ---------- SIGNAL ----------
void handle_sigint(int) {
    g_stop.store(true);
    g_runtime.saveStopFlag.store(true);
}

// ---------- ARGS ----------
struct CLIOptions {
    std::string inputPath;
    std::string palettePath;
    std::string expr;
    int bench = 1;
    int precision=0,threads=0,width=0,height=0,iterations=0,chains=-1,samples=0,flame=-1;
    bool help = false;
};

CLIOptions parseArgs(int argc, char** argv) {
    const auto resources=octo_paths::resourceRoot(octo_paths::executableDir(argv[0]));
    CLIOptions opt;
    auto integer=[](const std::string& v){size_t end=0;int n=std::stoi(v,&end);if(end!=v.size())throw std::invalid_argument("invalid integer: "+v);return n;};

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "--with" && i + 1 < argc) {
            opt.inputPath = argv[++i];
        }
        else if ((arg == "-p" || arg == "--palette") && i + 1 < argc) {
            opt.palettePath = argv[++i];
        }
        else if (arg == "-e" && i + 1 < argc) {
            opt.expr = argv[++i];
        }
        else if(arg=="--precision" && i+1<argc){opt.precision=integer(argv[++i]);if(opt.precision!=32&&opt.precision!=64&&opt.precision!=128&&opt.precision!=256&&opt.precision!=512)throw std::invalid_argument("invalid precision");}
        else if(arg=="--preset"&&i+1<argc){opt.inputPath=octo_paths::presetPath(resources,argv[++i]).string();}
        else if(arg=="--threads"&&i+1<argc){opt.threads=integer(argv[++i]);if(opt.threads<0||opt.threads>1024)throw std::invalid_argument("invalid threads");}
        else if(arg=="--width"&&i+1<argc){opt.width=integer(argv[++i]);if(opt.width<=0)throw std::invalid_argument("invalid width");}
        else if(arg=="--height"&&i+1<argc){opt.height=integer(argv[++i]);if(opt.height<=0)throw std::invalid_argument("invalid height");}
        else if(arg=="--iterations"&&i+1<argc){opt.iterations=integer(argv[++i]);if(opt.iterations<=0)throw std::invalid_argument("invalid iterations");}
        else if(arg=="--chains"&&i+1<argc){opt.chains=integer(argv[++i]);if(opt.chains<0||opt.chains>100000000)throw std::invalid_argument("invalid chains");}
        else if(arg=="--samples"&&i+1<argc){opt.samples=integer(argv[++i]);if(opt.samples<1||opt.samples>1024)throw std::invalid_argument("invalid samples");}
        else if(arg=="--flame-dynamics"){opt.flame=1;}
        else if(arg=="--no-flame-dynamics"){opt.flame=0;}
        else if (arg == "--bench" && i + 1 < argc) {
            opt.bench = integer(argv[++i]);
        }
        else if (arg == "-h" || arg == "--help") {
            opt.help = true;
        } else throw std::invalid_argument("unknown or incomplete option: "+arg);
    }

    return opt;
}

// ---------- HELP ----------
void printHelp() {
    printf(
        "Fractal CLI\n\n"
        "Usage:\n"
        "  octofractalis-cli [options]\n\n"
        "Options:\n"
        "  --with <file>        Load state from JSON or PNG\n"
        "  -p, --palette <img>  Extract palette from image\n"
        "  -e \"expr\"            Override expression\n"
        "  --precision N       FP32/64 or fixed 128/256/512\n"
        "  --preset NAME       Load presets/NAME.json\n"
        "  --threads N         Limit CPU threads (0 = automatic)\n"
        "  --width W --height H   Override output size\n"
        "  --iterations N      Override maximum orbit length\n"
        "  --chains N          IFS trajectory budget (0 = per pixel)\n"
        "  --samples N         Samples per pixel\n"
        "  --flame-dynamics | --no-flame-dynamics   Sample C instead of initial Z\n"
        "  --bench N            Run N times and average\n"
        "  -h                   Show this help\n"
    );
}

// ---------- OVERRIDE ----------
void applyOverrides(const CLIOptions& opt) {
    state.cpuThreads=opt.threads;
    if(opt.width)state.renderWidth=opt.width;
    if(opt.height)state.renderHeight=opt.height;
    if(opt.width||opt.height)state.renderResMultiplier=1;
    if(opt.iterations){state.iterations=opt.iterations;state.orbit.burnIn=std::min(state.orbit.burnIn,opt.iterations-1);}
    if(opt.samples)state.orbit.samples=opt.samples;
    if(opt.chains>=0||opt.flame>=0){
        if(state.render_type!=RenderType::IFS)throw std::invalid_argument("IFS options require IFS");
        if(opt.chains>=0)state.orbit.ifsChains=opt.chains;
        if(opt.flame>=0)state.orbit.ifsFlameDynamics=opt.flame!=0;
    }
    if (!opt.expr.empty()) {
        state.expressionStorage[0] = opt.expr;
    }


}

// ---------- MODE ----------
const char* modeToStr(int mode) {
    switch (mode) {
        case 2: return "Complex";
        case 4: return "Quaternion";
        case 8: return "Octonion";
        default: return "Unknown";
    }
}

// ---------- PRINT ----------
void printVec(const char* name, const double* v, int count) {
    printf("%s: [", name);

    for (int i = 0; i < count; ++i) {
        printf("%.6f", v[i]);

        if (i < count - 1) {
            printf(", ");
        }
    }

    printf("]\n");
}

void printColors(const char* name, const uint32_t* colors, size_t count) {
    printf("%s: [", name);

    for (size_t i = 0; i < count; ++i) {
        printf("\"0x%06X\"", colors[i] & 0xFFFFFF);

        if (i < count - 1) {
            printf(", ");
        }
    }

    printf("]\n");
}

void printConfig() {
    printf("\n=========== FRACTAL CONFIG ===========\n");

    // Core
    printf("\n[Core]\n");
    printf("Mode:              %s\n", modeToStr(state.mode));
    printf("Render type:       %s\n", state.render_type == RenderType::Flame ? "Flame" : state.render_type==RenderType::Buddhabrot?"Buddhabrot":state.render_type==RenderType::IFS?"IFS":"Normal");

    if (state.render_type == RenderType::Flame || state.render_type==RenderType::IFS) {
        for (int i = 0; i < 4; ++i) {
            if (!state.expressionStorage[i].empty())
                printf("Expression %d:      %s\n",
                       i + 1,
                       state.expressionStorage[i].c_str());
        }
    } else {
        printf("Expression:        %s\n",
               state.expressionStorage[0].c_str());
    }
    
    printf("Precision:         %s %d\n",state.exact.fractionBits?"fixed":"FP",state.exact.fractionBits?state.exact.fractionBits:state.nativeBits);
    printf("Iterations:        %d\n", state.iterations);
    if(state.render_type==RenderType::Normal||state.render_type==RenderType::Buddhabrot)printf("Escape Radius:     %.6f\n", state.escapeRadius);
    if(state.render_type!=RenderType::Normal){
        printf("Burn-in:           %d\n",state.orbit.burnIn);
        if(state.render_type==RenderType::IFS){
            printf("Flame dynamics:    %s\n",state.orbit.ifsFlameDynamics?"yes":"no");
            printf("Chains:            %d (0 = samples/pixel)\n",state.orbit.ifsChains);
            printf("Seed domain:       %s\n",state.orbit.ifsSampling==0?"viewport":state.orbit.ifsSampling==1?"world":"adaptive world");
        }else printf("Seed domain:       %s\n",state.render_type==RenderType::Flame?(state.orbit.lightWorldSample?"world":"viewport"):(state.orbit.viewportSample?"viewport":state.orbit.adaptiveBuddha&&!state.exact.fractionBits?"adaptive world":"world"));
        if(state.render_type!=RenderType::IFS||state.orbit.ifsChains==0)printf("Samples / pixel:   %d\n",state.orbit.samples);
    }

    // Render
    printf("\n[Render]\n");
    printf("Resolution:        %d x %d\n", state.renderWidth, state.renderHeight);
    printf("Resolution Scale:  %d\n", state.renderResMultiplier);
    printf("Zoom:              %.6f\n", state.zoom);
    printf("Offset:            (%.6f, %.6f)\n", state.offsetX, state.offsetY);

    // Flags
    printf("\n[Flags]\n");
    if(state.render_type==RenderType::IFS)printf("Sample variable:   %s\n",state.orbit.ifsFlameDynamics?"C":"Z");
    else printf("Julia Mode:        %s\n",state.isJulia?"yes":"no");
    printf("Show Lake:         %s\n", state.showLake ? "yes" : "no");
    printf("Ignore Iteration:  %s\n", state.ignore_it ? "yes" : "no");

    // Vectors
    printf("\n[Vectors]\n");
    printVec("Julia C", state.juliaC, 8);
    printVec("Z Init ", state.zInit, 8);

    // Palette
    printf("\n[Palette]\n");
    printf("Out Colors to Extract:   %d\n", state.paletteSeedOut);
    printf("Lake Colors to Extract:  %d\n", state.paletteSeedLake);
    printf("Out Gradient Count:   %d\n", state.outGradCount);
    printf("Lake Gradient Count:  %d\n", state.lakeGradCount);

    printColors("Seed Out ", state.seedOut.data(), state.seedOut.size());
    printColors("Seed Lake", state.seedLake.data(), state.seedLake.size());

    printf("======================================\n\n");
}

// ---------- PALETTE ----------
void regenPalettes(std::vector<uint32_t>& palOut, std::vector<uint32_t>& palLake) {
    if (state.outGradCount < 0) state.outGradCount = 0;
    if (state.lakeGradCount < 0) state.lakeGradCount = 0;

    uint32_t countout = state.seedOut.size()*(1+state.outGradCount);
    uint32_t countlake = state.seedLake.size()*(1+state.lakeGradCount);

    palOut.resize(countout);
    palLake.resize(countlake);


    palOut.resize(countout);
    palLake.resize(countlake);

    generate_on_cpu(state.seedOut.data(), state.seedOut.size(), countout, palOut.data());
    generate_on_cpu(state.seedLake.data(), state.seedLake.size(), countlake, palLake.data());
}

// ---------- RUN ----------
inline double runOnce(const std::vector<uint32_t>& palOut, const std::vector<uint32_t>& palLake, const std::string path_) {
    g_runtime.saveStopFlag.store(false);

    int w = state.renderWidth * state.renderResMultiplier;
    int h = state.renderHeight * state.renderResMultiplier;

    SavePNGThread(
        palOut,
        palLake,
        w,
        h,
        state,
        std::ref(g_runtime),
        path_
    );


    return g_runtime.lastGenTime;
}

// ---------- BENCH ----------
inline void runBench(
    int count,
    const std::vector<uint32_t>& palOut,
    const std::vector<uint32_t>& palLake,
    const std::string path_
) {
    double total = 0.0;

    for (int i = 0; i < count; ++i) {
        if (g_stop.load()) {
            break;
        }

        double t = runOnce(palOut, palLake, path_);
        if(g_runtime.saveStopFlag.load())break;
        total += t;
        printf("[%d/%d] %.6f ms\n", i + 1, count, t);
    }

    if (count > 0) {
        printf("\nAverage: %.6f ms\n", total / count);
    }
}

// ---------- MAIN ----------
int main(int argc, char** argv) {
    std::signal(SIGINT, handle_sigint);
    
    printf("App Version: %s\n", APP_VERSION);

    CLIOptions opt;
    try{opt=parseArgs(argc,argv);if(opt.bench<1)throw std::invalid_argument("benchmark count must be positive");}
    catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
    if(opt.help){printHelp();return 0;}
    const std::string img_folder = "./images/";

    try {
        if (!std::filesystem::exists(img_folder)) {
            std::filesystem::create_directories(img_folder);
        }
    }
    catch (const std::filesystem::filesystem_error& e) {
        printf("Error creating directory: %s\n", e.what());
    }

    if (!loadInputState(state, opt.inputPath)) {
        return 1;
    }
    
    try{applyOverrides(opt);}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
    if(opt.precision){
        if(opt.precision==32||opt.precision==64){state.nativeBits=opt.precision;state.exact.fractionBits=0;}
        else if(opt.precision==128||opt.precision==256||opt.precision==512){state.exact=exactValues(state);state.exact.fractionBits=opt.precision;}
        else{fprintf(stderr,"Invalid precision\n");return 1;}
    }

    if(state.renderWidth>16384||state.renderHeight>16384||state.iterations>65535||(state.render_type==RenderType::IFS&&state.exact.fractionBits)){fprintf(stderr,"Invalid dimensions, iterations or IFS precision\n");return 1;}
    if (!opt.palettePath.empty()) {

        if (ApplyPaletteExtraction(state, opt.palettePath)) {

            printf(
                "Palette extracted from image: %s\n",
                opt.palettePath.c_str()
            );

        } else {

            printf(
                "Palette extraction skipped.\n"
            );
        }
    }
    printConfig();

    std::vector<uint32_t> palOut, palLake;
    palOut.reserve(32*(1+256)); // 32 max colors and 256 max gradients between each color
    palLake.reserve(32*(1+256));

    regenPalettes(palOut, palLake);

    if (opt.bench > 1) {
        runBench(opt.bench, palOut, palLake, img_folder);
    }
    else {
        double t = runOnce(palOut, palLake, img_folder);
        printf("Time: %.6f ms\n", t);
    }

    if (g_stop.load()) {
        printf("\nInterrupted.\n");
    }

    return g_stop.load()?130:g_runtime.saveStopFlag.load()?1:0;
}
