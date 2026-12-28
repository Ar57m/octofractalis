#include <csignal>
#include "resource_paths.h"
#include "memory_policy.h"
#include <memory>
#include <unordered_map>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_dialog.h>
#include "imgui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"

#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include "preview_validation.h"
#include "preview_cache.h"
#include "expression_help.h"
#include "core/fractal_interface.h"


const char* APP_VERSION = "v0.8.1";

static SDL_Window* g_window = nullptr;
static SDL_Renderer* g_renderer = nullptr;
static SDL_Texture* g_pFractalTexture = nullptr;

static int g_currentTexW = 0;
static int g_currentTexH = 0;
static bool g_isFullscreen = false;


RuntimeState g_runtime;

AppState state;

enum class PendingAction : uint8_t {
    None,
    LoadState,
    ExtractPalette
};

// Replace g_hasNewFile with this:
static std::atomic<PendingAction> g_pendingAction{PendingAction::None};
static char g_pendingPathBuffer[2048];
static std::mutex g_pendingPathMutex;

static void SDLCALL OpenFileCallback(
    void* userdata, 
    const char* const* files, 
    int
) {
    std::lock_guard lock(g_pendingPathMutex);
    // Only accept a file if we aren't already processing one
    if (files && files[0] && g_pendingAction.load() == PendingAction::None) {
        
        // Copy path safely to your 2048 buffer
        strncpy(g_pendingPathBuffer, files[0], sizeof(g_pendingPathBuffer) - 1);
        g_pendingPathBuffer[sizeof(g_pendingPathBuffer) - 1] = '\0';
        
        // Retrieve the action type from userdata and signal the main thread
        PendingAction action = static_cast<PendingAction>(reinterpret_cast<uintptr_t>(userdata));
        g_pendingAction.store(action, std::memory_order_release);
    }
}

void SetupCyberpunkStyle() {
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 2.0f;
    style.ItemSpacing = ImVec2(8, 8);
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.05f, 0.06f, 0.95f);
    colors[ImGuiCol_Text] = ImVec4(0.00f, 1.00f, 0.80f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.20f, 0.22f, 0.27f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.90f, 0.00f, 0.40f, 0.80f);
    colors[ImGuiCol_Button] = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.90f, 0.00f, 0.40f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(1.00f, 0.20f, 0.60f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.90f, 0.00f, 0.40f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.00f, 1.00f, 0.80f, 1.00f);
}

void ToggleFullscreen() {
    g_isFullscreen = !g_isFullscreen;
    SDL_SetWindowFullscreen(g_window, g_isFullscreen);
}

bool UploadFractalTexture(int w,int h,const uint8_t* pixels){
    if(w<1||h<1||!pixels)return false;
    if(w==g_currentTexW&&h==g_currentTexH&&g_pFractalTexture){
        if(SDL_UpdateTexture(g_pFractalTexture,nullptr,pixels,w*4))return true;
        g_runtime.setError(SDL_GetError());return false;
    }
    auto* texture=SDL_CreateTexture(g_renderer,SDL_PIXELFORMAT_ABGR8888,SDL_TEXTUREACCESS_STREAMING,w,h);
    if(!texture){g_runtime.setError(SDL_GetError());return false;}
    if(!SDL_UpdateTexture(texture,nullptr,pixels,w*4)){
        g_runtime.setError(SDL_GetError());SDL_DestroyTexture(texture);return false;
    }
    if(g_pFractalTexture)SDL_DestroyTexture(g_pFractalTexture);
    g_pFractalTexture=texture;g_currentTexW=w;g_currentTexH=h;return true;
}

static bool EditString(const char* label,std::string& value,size_t maxSize=1024){
    std::vector<char> buffer(std::max(maxSize,value.size()+1),0);
    std::copy(value.begin(),value.end(),buffer.begin());
    if(ImGui::InputText(label,buffer.data(),buffer.size())){value=buffer.data();return true;}return false;
}
static bool EditExact(const char* label,AppState& s,std::string ExactSettings::*member,int index=-1,bool initialZ=false){
    auto field=[&](AppState& st)->std::string&{
        return index>=0?(initialZ?st.exact.z[index]:st.exact.c[index]):st.exact.*member;
    };
    struct Draft {std::string text;bool active=false;};
    static std::unordered_map<ImGuiID,Draft> drafts;
    auto& draft=drafts[ImGui::GetID(label)];
    if(!draft.active)draft.text=field(s);
    char buffer[4098]{};
    if(draft.text.size()>=sizeof(buffer))draft.text.resize(sizeof(buffer)-1);
    std::copy(draft.text.begin(),draft.text.end(),buffer);
    bool enter=ImGui::InputText(label,buffer,sizeof(buffer),ImGuiInputTextFlags_EnterReturnsTrue);
    draft.text=buffer;
    draft.active=ImGui::IsItemActive();
    if((enter||ImGui::IsItemDeactivatedAfterEdit())&&draft.text!=field(s)){
        try{
            if(draft.text.empty())throw std::invalid_argument("empty decimal");
            AppState next=s;field(next)=draft.text;
            syncExactApprox(next);validateExactState(next);
            s=std::move(next);return true;
        }catch(const std::exception& e){g_runtime.setError(std::string(label)+": "+e.what());draft.text=field(s);}
    }
    return false;
}

static bool DragNative(const char* label,AppState& s,double& value,std::string& exact){
    double candidate=value;
    if(!ImGui::DragScalar(label,ImGuiDataType_Double,&candidate,0.001f,nullptr,nullptr,"%.12g"))return false;
    if(!std::isfinite(candidate)||(s.nativeBits==32&&std::abs(candidate)>std::numeric_limits<float>::max())){
        g_runtime.setError(std::string(label)+": value outside selected native precision");return false;
    }
    value=candidate;exact.clear();return true;
}
static bool setResolution(AppState& s,int w,int h){
    if(!validImageSize(w,h)){g_runtime.setError("Resolution exceeds 64 megapixels or 16384 pixels per side");return false;}
    AppState next=s;next.renderWidth=w;next.renderHeight=h;next.renderResMultiplier=1;
    try{validateExactState(next);}catch(const std::exception& e){g_runtime.setError(e.what());return false;}
    s=std::move(next);return true;
}
static void normalizeLoadedResolution(AppState& s){
    if(s.renderResMultiplier==1)return;
    const int w=s.renderWidth*s.renderResMultiplier,h=s.renderHeight*s.renderResMultiplier;
    if(validImageSize(w,h))setResolution(s,w,h);
}
static bool ResolutionControls(AppState& s){
    const char* labels[]={"1:1","4:3","3:2","16:9","21:9","3:4","2:3","9:16","Custom"};
    constexpr int aw[]={1,4,3,16,21,3,2,9},ah[]={1,3,2,9,9,4,3,16};
    const char* heights[]={"180","360","480","720","1K (1080)","2K (1440)","4K (2160)","8K (4320)","Custom"};
    constexpr int sizes[]={180,360,480,720,1080,1440,2160,4320};
    int shortSide=std::min(s.renderWidth,s.renderHeight);
    int ratio=8,res=8;
    for(int i=0;i<8;++i){auto p=resolutionPreset(aw[i],ah[i],shortSide);if(p[0]==s.renderWidth&&p[1]==s.renderHeight){ratio=i;break;}}
    for(int i=0;i<8;++i)if(shortSide==sizes[i])res=i;
    static bool custom=false;
    bool changed=false;
    if(ImGui::Combo("Aspect ratio",&ratio,labels,9)){
        custom=ratio==8;
        if(!custom){auto p=resolutionPreset(aw[ratio],ah[ratio],shortSide);changed|=setResolution(s,p[0],p[1]);}
    }
    if(ImGui::Combo("Resolution",&res,heights,9)){
        custom=res==8;
        if(!custom){
            auto p=ratio<8?resolutionPreset(aw[ratio],ah[ratio],sizes[res]):resolutionPreset(s.renderWidth,s.renderHeight,sizes[res]);
            changed|=setResolution(s,p[0],p[1]);
        }
    }
    ImGui::Checkbox("Exact dimensions",&custom);
    if(custom){
        int w=s.renderWidth,h=s.renderHeight;
        bool edit=ImGui::InputInt("Width",&w,0,0,ImGuiInputTextFlags_EnterReturnsTrue);
        edit|=ImGui::InputInt("Height",&h,0,0,ImGuiInputTextFlags_EnterReturnsTrue);
        if(edit)changed|=setResolution(s,w,h);
    }
    ImGui::Text("%d x %d",s.renderWidth,s.renderHeight);
    changed|=ImGui::SliderInt("Preview %",&s.previewPercent,5,100);
    if(ImGui::TreeNode("Advanced camera aspect")){
        bool use=s.aspectWidth>0;
        AppState next=s;
        bool edit=false;
        if(ImGui::Checkbox("Override camera aspect",&use)){next.aspectWidth=use?s.renderWidth:0;next.aspectHeight=use?s.renderHeight:0;edit=true;}
        if(use){
            edit|=ImGui::InputInt("Aspect width",&next.aspectWidth,0,0,ImGuiInputTextFlags_EnterReturnsTrue);
            edit|=ImGui::InputInt("Aspect height",&next.aspectHeight,0,0,ImGuiInputTextFlags_EnterReturnsTrue);
        }
        if(edit){try{if(use&&(next.aspectWidth<1||next.aspectWidth>16384||next.aspectHeight<1||next.aspectHeight>16384))throw std::invalid_argument("invalid camera aspect");validateExactState(next);s=std::move(next);changed=true;}catch(const std::exception& e){g_runtime.setError(e.what());}}
        ImGui::TreePop();
    }
    return changed;
}
static bool StepSlider(const char* label,int& value,std::vector<int> levels,int maxValue=100000000){
    for(int& v:levels)v=std::min(v,maxValue);
    levels.push_back(value);
    std::sort(levels.begin(),levels.end());
    levels.erase(std::unique(levels.begin(),levels.end()),levels.end());
    int index=int(std::lower_bound(levels.begin(),levels.end(),value)-levels.begin());
    std::string display=value==0&&std::string(label)=="Chains"?"Per-pixel":std::to_string(value);
    if(ImGui::SliderInt(label,&index,0,int(levels.size())-1,display.c_str(),ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_NoInput)){
        value=levels[index];return true;
    }
    return false;
}

void AsyncRenderThread(std::vector<uint32_t> pO,std::vector<uint32_t> pL,int w,int h,AppState s,
        std::string errorKey,octo_preview::Cache& cache){
    g_runtime.isAsyncRendering=true;
    try{
        octo_preview::render(s,w,h,pO,pL,g_runtime.renderStopFlag,&cache,[&](octo_preview::Frame frame){
            std::lock_guard lock(g_runtime.renderBufferMutex);
            g_runtime.asyncRgbaBuf=std::move(frame.pixels);
            g_runtime.renderedState=std::move(frame.state);
            g_runtime.renderedW=w;g_runtime.renderedH=h;
            g_runtime.lastGenTime=frame.milliseconds;
            g_runtime.renderBufferReady=true;
        });
    }catch(const std::exception& e){if(!g_runtime.renderStopFlag)g_runtime.setPreviewError(e.what(),errorKey);}
    g_runtime.isAsyncRendering=false;
}

void CleanupAndExit() {
    // 1. Tell the system we are trying to stop
    g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);
    g_runtime.saveStopFlag.store(true, std::memory_order_relaxed);

    // 2. Wait for the thread to finish its current job
    if (g_runtime.renderThread.joinable()) {
        g_runtime.renderThread.join(); 
    }

    if(g_runtime.saveThread.joinable())g_runtime.saveThread.join();
    // 3. Now destroy everything in order
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (g_pFractalTexture) SDL_DestroyTexture(g_pFractalTexture);
    SDL_DestroyRenderer(g_renderer);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
}

volatile std::sig_atomic_t g_SignalExitRequested = 0;

void SignalHandler(int signum) {
    g_SignalExitRequested = 1; // Just set the flag and get out!
}


static int ExpressionFilter(ImGuiInputTextCallbackData* data)
{
    const char c = (char)data->EventChar;

    if (std::isspace((unsigned char)c))
        return 1; // reject

    if ((c >= '0' && c <= '9') ||
        (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            c == '+' || c == '-' || c == '*' || c == '/' ||
            c == '^' || c == '%' ||
            c == '(' || c == ')' ||
            c == '[' || c == ']' ||
            c == ',' || c == '.' ||
            c == '<' || c == '>' ||
            c == '=' || c == '&' || c == '|' || c == '!' || c == '?' || c == ':')
        return 0; // accept

    return 1; // reject
}












int main(int, char** argv) {
    octo_memory::configureViewer();
    octo_memory::IdleRelease memoryRelease;
    std::signal(SIGINT, SignalHandler);  // Catch Ctrl+C
    std::signal(SIGTERM, SignalHandler); // Catch termination

    printf("App Version: %s\n", APP_VERSION);
    
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("Error: SDL_Init(): %s\n", SDL_GetError());
        return -1;
    }

    g_window = SDL_CreateWindow("OCTO FRACTALIS", state.winWidth, state.winHeight, SDL_WINDOW_RESIZABLE);
    if (!g_window){SDL_Quit();return -1;}

    g_renderer = SDL_CreateRenderer(g_window, nullptr);
    if (!g_renderer){SDL_DestroyWindow(g_window);SDL_Quit();return -1;}

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();

    ImGui_ImplSDL3_InitForSDLRenderer(g_window, g_renderer);
    ImGui_ImplSDLRenderer3_Init(g_renderer);
    SetupCyberpunkStyle();

    const auto resources=octo_paths::resourceRoot(octo_paths::executableDir(argv[0]));
    const std::string img_folder = (resources/"images").string();
    const std::string jsonFolder = (resources/"jsons").string();

    try {
        if (!std::filesystem::exists(img_folder)) {
            std::filesystem::create_directories(img_folder);
        }
        if (!std::filesystem::exists(jsonFolder)) {
            std::filesystem::create_directories(jsonFolder);
        }
    }
    catch (const std::filesystem::filesystem_error& e) {
        printf("Error creating directory: %s\n", e.what());
    }

    std::vector<uint8_t> rgbaBuf;
    std::vector<uint32_t> palOut, palLake;
    palOut.reserve(32*(1+256)); // 32 max colors and 256 max gradients between each color
    palLake.reserve(32*(1+256));

    auto regenPalettes = [&]() {
        if (state.outGradCount < 0) state.outGradCount = 0;
        if (state.lakeGradCount < 0) state.lakeGradCount = 0;
        uint32_t countout = state.seedOut.size()*(1+state.outGradCount);
        uint32_t countlake = state.seedLake.size()*(1+state.lakeGradCount);

        palOut.resize(countout);
        palLake.resize(countlake);

        generate_on_cpu(state.seedOut.data(), state.seedOut.size(), countout, palOut.data());
        generate_on_cpu(state.seedLake.data(), state.seedLake.size(), countlake, palLake.data());
        
    };
    regenPalettes();
    

    const int TARGET_FPS = 60;
    const int FRAME_TARGET_MS = 1000 / TARGET_FPS;
    
    static std::string g_NotificationText = "";
    static uint64_t g_NotificationExpireTime = 0;
    bool notificationError=false;
    PreviewValidation validation;
    octo_preview::Cache previewCache;
    std::string actionErrorKey,previewError,previewAttemptKey;
    auto stateKey=[&](){
        try{return SaveState(state);}catch(const std::exception&){return std::string("invalid state");}
    };
    auto notify=[&](std::string text,bool error=false){
        g_NotificationText=std::move(text);notificationError=error;
        g_NotificationExpireTime=SDL_GetTicks()+(error?2200:3500);
        actionErrorKey=error?stateKey():std::string{};
    };

    bool done = false;
    AppState displayedState;
    std::shared_ptr<const std::vector<uint8_t>> displayedPixels;
    bool hasDisplayed=false;
    while (!done) {
        if (g_SignalExitRequested) done = true;
        uint64_t frameStart = SDL_GetTicks();

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) done = true;
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(g_window)) done = true;
            
            if (event.type == SDL_EVENT_DROP_FILE) {
                const char* path = event.drop.data;

                if (path && path[0] != '\0') {
                    std::string droppedPath = path;
                    memoryRelease.noteWork();
                    float dropX = event.drop.x;
                    float dropY = event.drop.y;

                    bool droppedOnGUI = state.showGUI && (dropX >= std::max(1,state.winWidth-state.guiWidth)) && (dropY > state.winHeight * 0.4f);

                    if (droppedOnGUI) {
                        if (ApplyPaletteExtraction(state, droppedPath)) {
                            regenPalettes();
                            state.needsRender = true;

                            notify("Extracted palette from image.");
                        } else {
                            notify("Palette extraction skipped.",true);
                        }



                    }else {
                        // FRACTAL VIEW DROP (Left Side / Full Screen)
                        g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);

                        if (g_runtime.renderThread.joinable()) {
                            g_runtime.renderThread.join();
                        }

                        if (loadInputState(state, droppedPath)) {
                            if(state.exact.fractionBits)state.exact=exactValues(state);
                            normalizeLoadedResolution(state);
                            size_t lastSlash = droppedPath.find_last_of("/\\");
                            std::string filename = (lastSlash == std::string::npos)
                                ? droppedPath
                                : droppedPath.substr(lastSlash + 1);

                            notify("Loaded View: " + filename);


                            regenPalettes();
                            state.needsRender = true;
                        } else {
                            notify("Failed to load file!",true);

                        }
                    }
                }
            }
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        if (!io.WantTextInput && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId) && ImGui::IsKeyPressed(ImGuiKey_Tab)) { state.showGUI = !state.showGUI; if (state.realtimeExpression) state.needsRender = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_F11)) ToggleFullscreen();
        if (!io.WantTextInput && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId) && (ImGui::IsKeyPressed(ImGuiKey_Enter)||ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) state.needsRender = true;

        bool ctrl = ImGui::GetIO().KeyCtrl;
        if (!io.WantTextInput && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId) && !g_runtime.saveTask.active && ctrl && ImGui::IsKeyPressed(ImGuiKey_S)&&validation.update(state).empty()) {
            g_runtime.saveTask.active = true;

            g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);
            if (g_runtime.renderThread.joinable()) {
                g_runtime.renderThread.join();
            }

            if (g_runtime.saveThread.joinable()) {
                g_runtime.saveThread.join();
            }

            g_runtime.saveStopFlag.store(false, std::memory_order_relaxed);

            memoryRelease.noteWork();
            try{g_runtime.saveThread = std::thread(
                SavePNGThread,
                palOut, palLake,
                state.renderWidth * state.renderResMultiplier,
                state.renderHeight * state.renderResMultiplier,
                state,
                std::ref(g_runtime),
                img_folder
            );}catch(const std::exception& e){g_runtime.saveTask.active=false;g_runtime.setError(e.what());}
        }
        SDL_GetWindowSize(g_window, &state.winWidth, &state.winHeight);

        const int viewW=std::max(1,state.winWidth-(state.showGUI?state.guiWidth:0)),viewH=std::max(1,state.winHeight);

        // Buttons file handling
        PendingAction action;
        std::string selectedPath;
        {
            std::lock_guard lock(g_pendingPathMutex);
            action=g_pendingAction.load(std::memory_order_relaxed);
            if(action!=PendingAction::None){
                selectedPath=g_pendingPathBuffer;
                g_pendingAction.store(PendingAction::None,std::memory_order_relaxed);
            }
        }

        if (action != PendingAction::None) {
            memoryRelease.noteWork();

            // Stop and join the render thread safely before messing with data
            g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);
            if (g_runtime.renderThread.joinable()) {
                g_runtime.renderThread.join();
            }

            // --- Branch based on which button was clicked ---
            if (action == PendingAction::LoadState) {
                if (loadInputState(state, selectedPath)) {
                    if(state.exact.fractionBits)state.exact=exactValues(state);
                            normalizeLoadedResolution(state);
                    size_t lastSlash = selectedPath.find_last_of("/\\");
                    std::string filename = (lastSlash == std::string::npos)
                        ? selectedPath
                        : selectedPath.substr(lastSlash + 1);

                    notify("Loaded View: " + filename);
                    regenPalettes();
                    state.needsRender = true;
                }
                else {
                    notify("Failed to load file!",true);
                }

            }
            else if (action == PendingAction::ExtractPalette) {
                if (ApplyPaletteExtraction(state, selectedPath)) {
                    regenPalettes();
                    state.needsRender = true;
                    notify("Extracted palette from image.");
                } 
                else {
                    notify("Palette extraction skipped.",true);
                }

            }
        }



        const double imageAspect=double(state.renderWidth)/state.renderHeight;
        const double fitW=std::min(double(viewW),viewH*imageAspect),fitH=fitW/imageAspect;
        const double fitX=(viewW-fitW)*.5,fitY=(viewH-fitH)*.5;
        const double u=(io.MousePos.x-fitX)/fitW,v=(io.MousePos.y-fitY)/fitH;
        const double aspect=cameraAspect(state);
        bool mouseInRender=u>=0&&u<1&&v>=0&&v<1;
        bool isFocused = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS);
        bool interacting = false;
        if (mouseInRender && !io.WantCaptureMouse && isFocused && !g_runtime.saveTask.active) {
            if (ImGui::IsMouseDown(0) && (io.MouseDelta.x!=0 || io.MouseDelta.y!=0)) {
                double dx=io.MouseDelta.x/fitW,dy=io.MouseDelta.y/fitH;
                if(state.exact.fractionBits){try{moveExactCamera(state,dx,dy,0,0,1);}catch(const std::exception& e){g_runtime.setError(e.what());}}
                else{double h=4/state.zoom;state.offsetX-=dx*h*aspect;state.offsetY-=dy*h;state.exact.x.clear();state.exact.y.clear();}
                interacting=true;
            }
            if (io.MouseWheel != 0.0f) {
                double factor=io.MouseWheel>0?1.15:0.87;
                if(state.exact.fractionBits){try{moveExactCamera(state,0,0,u,v,factor);}catch(const std::exception& e){g_runtime.setError(e.what());}}
                else{double h=4/state.zoom;state.zoom=std::clamp(state.zoom*factor,1e-15,1e300);double nh=4/state.zoom;
                    state.offsetX+=(u-.5)*(h-nh)*aspect;state.offsetY+=(v-.5)*(h-nh);state.exact.x.clear();state.exact.y.clear();state.exact.zoom.clear();}
                interacting=true;
            }
            if(interacting){g_runtime.lastInteractionTime=ImGui::GetTime();if(state.realtimeExpression)state.needsRender=true;g_runtime.renderStopFlag=true;}
        }

        if (auto error=g_runtime.takeError();!error.empty()){fprintf(stderr,"UI error: %s\n",error.c_str());notify(error,true);}
        if(auto error=g_runtime.takePreviewError();!error.message.empty()){
            if(error.key==previewAttemptKey&&error.key==stateKey())previewError=std::move(error.message);
        }
        if(!previewError.empty()&&previewAttemptKey!=stateKey())previewError.clear();
        if(notificationError&&!g_NotificationText.empty()&&actionErrorKey!=stateKey())g_NotificationText.clear();
        if (g_runtime.renderBufferReady) {
            std::lock_guard lock(g_runtime.renderBufferMutex);
            try{
                auto nextState=g_runtime.renderedState;
                auto pixels=std::move(g_runtime.asyncRgbaBuf);
                if(pixels&&pixels->size()==size_t(g_runtime.renderedW)*g_runtime.renderedH*4&&UploadFractalTexture(g_runtime.renderedW,g_runtime.renderedH,pixels->data())){
                    displayedState=std::move(nextState);
                    displayedPixels=std::move(pixels);hasDisplayed=true;
                    if(!previewError.empty()&&previewAttemptKey==stateKey())previewError.clear();
                }
            }catch(const std::exception& e){g_runtime.setError(e.what());}
            g_runtime.asyncRgbaBuf.reset();
            g_runtime.renderBufferReady=false;
        }
        if(!g_runtime.isAsyncRendering&&g_runtime.renderThread.joinable()){
            g_runtime.renderThread.join();memoryRelease.noteWork();
        }
        // Safe cleanup of finished save thread
        if(!g_runtime.saveTask.active&&g_runtime.saveThread.joinable()){
            g_runtime.saveThread.join();memoryRelease.noteWork();
            if(!g_runtime.saveTask.filename.empty()){
                notify("Saved "+std::filesystem::path(g_runtime.saveTask.filename).filename().string());
                g_runtime.saveTask.filename.clear();
            }
        }

        memoryRelease.poll(g_runtime.renderThread.joinable()||g_runtime.saveThread.joinable());
        const auto& inputError=validation.update(state);
        if((state.needsRender||!inputError.empty()) && g_runtime.isAsyncRendering)g_runtime.renderStopFlag.store(true);
        // 2. Trigger a new background render if needed and thread is idle
        bool debounceTimeout = (ImGui::GetTime() - g_runtime.lastInteractionTime > 0.25);
        if (state.needsRender && inputError.empty() && !interacting && debounceTimeout && !g_runtime.isAsyncRendering && !g_runtime.saveTask.active) {
            // Clean up the previous thread handle if it finished
            if (g_runtime.renderThread.joinable()) {
                g_runtime.renderStopFlag.store(true, std::memory_order_relaxed); // tell it to stop
                g_runtime.renderThread.join(); // wait until it actually stops
            }
            state.needsRender = false;
            g_runtime.renderStopFlag.store(false, std::memory_order_relaxed);

            g_runtime.isAsyncRendering=true;memoryRelease.noteWork();
            int pw=std::max(1,state.renderWidth*state.previewPercent/100),ph=std::max(1,state.renderHeight*state.previewPercent/100);
            previewAttemptKey=stateKey();
            AppState snapshot=state;
            if(!snapshot.aspectWidth){snapshot.aspectWidth=state.renderWidth;snapshot.aspectHeight=state.renderHeight;}
            try{g_runtime.renderThread=std::thread(AsyncRenderThread,palOut,palLake,pw,ph,snapshot,previewAttemptKey,std::ref(previewCache));}
            catch(const std::exception& e){g_runtime.isAsyncRendering=false;g_runtime.setError(e.what());}
        }

        if(g_pFractalTexture&&hasDisplayed){
            try{
                auto r=relativeImageRect(state,displayedState);
                if(std::all_of(r.begin(),r.end(),[](double x){return std::isfinite(x);})&&r[0]<1&&r[1]<1&&r[2]>0&&r[3]>0&&r[2]>r[0]&&r[3]>r[1]){
                    double x0=std::max(0.,r[0]),y0=std::max(0.,r[1]),x1=std::min(1.,r[2]),y1=std::min(1.,r[3]);
                    ImGui::GetBackgroundDrawList()->AddImage((ImTextureID)(intptr_t)g_pFractalTexture,
                        ImVec2(fitX+x0*fitW,fitY+y0*fitH),ImVec2(fitX+x1*fitW,fitY+y1*fitH),
                        ImVec2((x0-r[0])/(r[2]-r[0]),(y0-r[1])/(r[3]-r[1])),
                        ImVec2((x1-r[0])/(r[2]-r[0]),(y1-r[1])/(r[3]-r[1])));
                }
            }catch(...){} // A stale texture may be outside the new camera's range.
        }

        if(mouseInRender&&isFocused&&!interacting&&!io.WantCaptureMouse){
            try{
                std::string x,y,z;
                if(state.exact.fractionBits){
                    ExactCameraView view(state);
                    auto px=view.x+view.w*FixedCamera::fromDouble(u-.5),py=view.y+view.h*FixedCamera::fromDouble(v-.5);
                    if(!FixedCamera::error){
                        int digits=std::clamp(int(std::ceil(std::log10(state.zoom)))+5,8,512);
                        x=compactCoordinate(px.str(),digits);y=compactCoordinate(py.str(),digits);
                        {char buf[32];std::snprintf(buf,sizeof(buf),"%.6g",state.zoom);z=buf;}
                    }
                }else{
                    const double h=4/state.zoom;
                    x=decimalDouble(state.offsetX+(u-.5)*h*aspect);y=decimalDouble(state.offsetY+(v-.5)*h);z=decimalDouble(state.zoom);
                }
                if(!x.empty()){
                    std::string line="X: "+x+"   Y: "+y+"   Zoom: "+z;
                    auto* d=ImGui::GetBackgroundDrawList();auto size=ImGui::CalcTextSize(line.c_str());
                    d->PushClipRect(ImVec2(0,0),ImVec2(viewW,viewH),true);
                    d->AddRectFilled(ImVec2(8,viewH-size.y-16),ImVec2(24+size.x,viewH-4),IM_COL32(5,5,10,200),4);
                    d->AddText(ImVec2(16,viewH-size.y-10),IM_COL32(0,255,200,255),line.c_str());d->PopClipRect();
                }
            }catch(...){}
        }

        {
            ImDrawList* d = ImGui::GetBackgroundDrawList();

            char buf[64];
            double tmpp = g_runtime.lastGenTime;
            if (g_runtime.isAsyncRendering || g_runtime.saveTask.active)
                snprintf(buf, 64, "rendering...");
            else if (tmpp >= 0.0)
                snprintf(buf, 64, "%.2f ms", tmpp);
            else
                snprintf(buf, 64, "cancelled");

            ImVec2 textSize = ImGui::CalcTextSize(buf);

            float pad = 10.0f;
            ImVec2 pos = ImVec2(
                viewW - textSize.x - pad * 2,
                pad
            );

            d->AddRectFilled(
                pos,
                ImVec2(pos.x + textSize.x + pad, pos.y + textSize.y + pad),
                IM_COL32(5, 5, 10, 200),
                4
            );

            d->AddText(
                ImVec2(pos.x + pad * 0.5f, pos.y + pad * 0.5f),
                IM_COL32(255, 80, 180, 255),
                buf
            );
        }
        if(SDL_GetTicks()>=g_NotificationExpireTime)g_NotificationText.clear();
        const bool showError=!inputError.empty()||!previewError.empty()||notificationError;
        const auto& notice=!inputError.empty()?inputError:previewError.empty()?g_NotificationText:previewError;
        if(!notice.empty()){
            ImDrawList* d=ImGui::GetBackgroundDrawList();
            const float pad=10.0f,wrap=std::max(32.0f,float(viewW)-4*pad);
            ImVec2 pos(pad,pad);
            ImVec2 textSize=ImGui::CalcTextSize(notice.c_str(),nullptr,false,wrap);
            ImVec2 end(pos.x+textSize.x+2*pad,pos.y+textSize.y+pad);
            ImU32 color=showError?IM_COL32(255,80,80,255):IM_COL32(0,255,200,255);
            d->AddRectFilled(pos,end,IM_COL32(5,5,10,220),4);
            d->AddRect(pos,end,color,4);
            d->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(pos.x+pad,pos.y+pad*.5f),color,notice.c_str(),nullptr,wrap);
        }
        if (g_runtime.saveTask.active) {
            ImGui::OpenPopup("EXPORTING");

            ImGuiViewport* vp = ImGui::GetMainViewport();
            ImVec2 center = vp->GetCenter();

            ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(260, 100), ImGuiCond_Always); // <-- key fix

            if (ImGui::BeginPopupModal("EXPORTING", nullptr,
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar))
            {
                ImGui::TextColored(ImVec4(0,1,0.8f,1), "RENDER IN PROGRESS...");

                ImGui::Dummy(ImVec2(0, 10)); // spacing

                if (ImGui::Button("CANCEL", ImVec2(-1, 40))) {
                    g_runtime.saveStopFlag.store(true, std::memory_order_relaxed);
                }

                ImGui::EndPopup();
            }
        }

        if (state.showGUI && !g_runtime.saveTask.active) {
            ImGui::SetNextWindowPos(ImVec2((float)viewW, 0));
            ImGui::SetNextWindowSize(ImVec2((float)state.guiWidth, (float)state.winHeight));
            ImGui::Begin("CONSOLE", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar);
            ImGui::TextColored(ImVec4(0.9f, 0.0f, 0.4f, 1.0f), "FRACTAL VIEWER %s", APP_VERSION);
            
            ImGui::Separator();


            float bw = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;
            if (ImGui::Button("RESET VIEW", ImVec2(bw, 30))) state.ResetView();
            ImGui::SameLine();
            if (ImGui::Button("RESET ALL", ImVec2(bw, 30))) {state.ResetAll();previewCache.clear();memoryRelease.noteWork();regenPalettes();g_runtime.renderStopFlag=true;}
            if (ImGui::Button("SAVE JSON", ImVec2(bw, 30))) {
                std::string jsonPath =
                    MakeTimestampFilename(jsonFolder, "state", "json");

                SaveState(state, jsonPath, true);
            }
            ImGui::SameLine();
            if (ImGui::Button("LOAD PNG/JSON", ImVec2(bw, 30))) {
                static const SDL_DialogFileFilter filters[] = {
                    { "PNG and JSON", "png;json" },
                    { "PNG Images",   "png"      },
                    { "JSON Files",   "json"     }
                };

                SDL_ShowOpenFileDialog(
                    OpenFileCallback,
                    reinterpret_cast<void*>(static_cast<uintptr_t>(PendingAction::LoadState)), // Pass action type
                    g_window,
                    filters,
                    SDL_arraysize(filters),
                    nullptr,
                    false
                );
            }
            if(ImGui::BeginCombo("Preset","Load preset...")){
                const char* names[]={"Mandelbrot","Julia","Light Flame","Light Flame (world)","Buddhabrot","Buddhabrot (adaptive)","IFS","IFS + Flame dynamics","Fixed deep zoom","Fixed precision proof"};
                const char* paths[]={"mandelbrot","julia","flame-light","flame-light-world","buddhabrot","buddhabrot-adaptive","ifs","ifs-flame-dynamics","deep-zoom","precision-proof"};
                for(int i=0;i<IM_ARRAYSIZE(names);++i)if(ImGui::Selectable(names[i])){
                    if(loadInputState(state,octo_paths::presetPath(resources,paths[i]).string())){regenPalettes();g_runtime.renderStopFlag=true;state.needsRender=true;}
                    else g_runtime.setError("Could not load preset; check the presets directory next to OctoFractalis");
                }
                ImGui::EndCombo();
            }
            ImGui::Separator();
            const float footerHeight=112.0f;
            ImGui::BeginChild("##scroll",ImVec2(0,-footerHeight),true);
            if (ImGui::CollapsingHeader("ENGINE", ImGuiTreeNodeFlags_DefaultOpen)) {
                bool changed = false;
                static const char* modes[] = {
                    "Complex (2D)",
                    "Quaternion (4D)",
                    "Octonion (8D)"
                };

                int currentModeIndex = 0;
                if (state.mode == 2) currentModeIndex = 0;
                else if (state.mode == 4) currentModeIndex = 1;
                else if (state.mode == 8) currentModeIndex = 2;

                if (ImGui::Combo("Mode", &currentModeIndex, modes, IM_ARRAYSIZE(modes))) {
                    state.mode = (currentModeIndex == 0) ? 2 : (currentModeIndex == 1 ? 4 : 8);

                    for (int i = state.mode; i < 8; i++) {
                        state.juliaC[i] = 0.0f;
                        state.zInit[i] = 0.0f;state.exact.c[i].clear();state.exact.z[i].clear();
                    }

                    state.needsRender = true;
                }
                int algorithm=int(state.render_type);
                const char* algorithms[]={"Escape time","Flame (light)","Buddhabrot","IFS"};
                if(ImGui::Combo("Algorithm",&algorithm,algorithms,4)){if(algorithm==3&&state.exact.fractionBits){algorithm=int(state.render_type);g_runtime.setError("IFS needs FP32 or FP64");}else state.render_type=RenderType(algorithm);state.orbit.burnIn=std::min(state.orbit.burnIn,state.iterations-1);changed=true;}
                int precision=state.exact.fractionBits==128?2:state.exact.fractionBits==256?3:state.exact.fractionBits==512?4:state.nativeBits==32?0:1;
                const char* precisions[]={"FP32","FP64","Fixed 128","Fixed 256","Fixed 512"};
                if(ImGui::Combo("Precision",&precision,precisions,5)){
                    try{
                        AppState next=state;
                        if(precision>=2&&next.render_type==RenderType::IFS)throw std::invalid_argument("IFS needs FP32 or FP64");
                        if(precision>=2){next.exact=exactValues(next);next.exact.fractionBits=precision==2?128:precision==3?256:512;validateExactState(next);}
                        else{
                            syncExactApprox(next);next.exact.fractionBits=0;next.nativeBits=precision==0?32:64;
                            if(precision==0)for(int i=0;i<next.mode;++i)
                                if(std::abs(next.juliaC[i])>std::numeric_limits<float>::max()||std::abs(next.zInit[i])>std::numeric_limits<float>::max())throw std::invalid_argument("constants exceed FP32 range");
                        }
                        state=std::move(next);changed=true;
                    }catch(const std::exception& e){g_runtime.setError(e.what());}
                }
                if(ImGui::Button("Expression reference"))ImGui::OpenPopup("Expression reference");
                if(ImGui::BeginPopup("Expression reference",ImGuiWindowFlags_AlwaysAutoResize)){
                    ImGui::TextUnformatted("Expression reference");ImGui::SameLine();
                    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),ImGui::GetWindowWidth()-35));
                    if(ImGui::SmallButton("X")||ImGui::IsKeyPressed(ImGuiKey_Escape))ImGui::CloseCurrentPopup();
                    ImGui::BeginChild("reference",ImVec2(float(std::max(200,std::min(550,state.winWidth-64))),float(std::max(120,std::min(460,state.winHeight-100)))),true);
                    ImGui::PushTextWrapPos(0);ImGui::TextUnformatted(OCTO_EXPRESSION_HELP);ImGui::PopTextWrapPos();
                    ImGui::EndChild();ImGui::EndPopup();
                }
                for(int i=0;i<((algorithm==1||algorithm==3)?4:1);++i){std::string l="Expression "+std::to_string(i+1);if(EditString(l.c_str(),state.expressionStorage[i],MAX_EXPR_SIZE))changed=true;}
                const bool ifs=algorithm==3,densityMode=algorithm!=0;
                const bool usesEscape=algorithm==0||algorithm==2;
                if(densityMode)changed|=ImGui::Checkbox("Progressive preview",&state.orbit.progressive);
                if(ifs){
                    changed|=ImGui::Checkbox("Flame dynamics",&state.orbit.ifsFlameDynamics);
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("Off: sample initial Z with fixed C. On: sample C with fixed initial Z.");
                }else changed|=ImGui::Checkbox("Julia",&state.isJulia);
                if(algorithm==0||algorithm==1)changed|=ImGui::Checkbox("Fast mode",&state.fastMode);
                if(ImGui::InputInt("Iterations",&state.iterations,1,64)){
                    state.iterations=std::clamp(state.iterations,1,65535);
                    state.orbit.burnIn=std::min(state.orbit.burnIn,state.iterations-1);changed=true;
                }
                if(usesEscape){
                    if(state.exact.fractionBits)changed|=EditExact("Escape radius",state,&ExactSettings::radius);
                    else{
                        const double escapeMin=0.1,escapeMax=256.0;double radius=state.escapeRadius;
                        if(ImGui::DragScalar("Escape radius",ImGuiDataType_Double,&radius,0.1f,&escapeMin,&escapeMax,"%.6g")){
                            if(std::isfinite(radius)&&radius>0){state.escapeRadius=radius;state.exact.radius.clear();changed=true;}
                            else g_runtime.setError("Escape radius must be positive and finite");
                        }
                    }
                }
                if(densityMode){
                    ImGui::Separator();
                    if(ifs)changed|=StepSlider("Chains",state.orbit.ifsChains,{2048,8192,32768,131072,524288,2097152,8388608,33554432});
                    if(!ifs||state.orbit.ifsChains==0)changed|=StepSlider("Samples/px",state.orbit.samples,{1,2,4,8,16,32,64,128});
                    changed|=StepSlider("Burn-in",state.orbit.burnIn,{0,1,2,4,8,16,32,64,128,256,512,1024,state.iterations-1},state.iterations-1);
                    const char* domains[]={"Viewport","World","Adaptive world"};
                    if(ifs)changed|=ImGui::Combo("Seed domain",&state.orbit.ifsSampling,domains,3);
                    else if(algorithm==1){
                        int domain=state.orbit.lightWorldSample?1:0;
                        if(ImGui::Combo("Seed domain",&domain,domains,2)){state.orbit.lightWorldSample=domain==1;changed=true;}
                    }else{
                        int domain=state.orbit.viewportSample?0:(!state.exact.fractionBits&&state.orbit.adaptiveBuddha?2:1);
                        if(ImGui::Combo("Seed domain",&domain,domains,state.exact.fractionBits?2:3)){
                            state.orbit.viewportSample=domain==0;state.orbit.adaptiveBuddha=domain==2;changed=true;
                        }
                    }
                    if(ifs){
                        const char* colors[]={"Structural","Orbit","Hybrid"};
                        changed|=ImGui::Combo("Color",&state.orbit.ifsColor,colors,3);
                        if(ImGui::IsItemHovered())ImGui::SetTooltip("Structural: transform identity. Orbit: trajectory. Hybrid: both. With one transform, choose Orbit for varying color.");
                    }
                    if(ifs&&ImGui::TreeNode("Transform options")){
                        for(int i=0;i<4;++i)if(!state.expressionStorage[i].empty()){
                            ImGui::PushID(i);ImGui::Text("Transform %d",i+1);
                            double weight=state.orbit.ifsWeights[i];
                            if(ImGui::InputDouble("Weight",&weight,0.1,1,"%.4g")&&std::isfinite(weight)&&weight>=0){state.orbit.ifsWeights[i]=weight;changed=true;}
                            {
                                bool automatic=state.orbit.ifsColors[i]<0;
                                if(ImGui::Checkbox("Automatic color",&automatic)){state.orbit.ifsColors[i]=automatic?-1:.5;changed=true;}
                                if(!automatic){float c=float(state.orbit.ifsColors[i]);if(ImGui::SliderFloat("Color index",&c,0,1)){state.orbit.ifsColors[i]=c;changed=true;}}
                            }
                            ImGui::PopID();
                        }
                        changed|=EditString("Final transform",state.orbit.ifsFinal,MAX_EXPR_SIZE);
                        if(ImGui::IsItemHovered())ImGui::SetTooltip("Optional plot-only expression; does not change the next orbit point.");
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("Appearance")){
                        const char* filtersIFS[]={"None","Soft","Adaptive"};
                        const char* filtersLight[]={"None","Soft","Strong"};
                        changed|=ImGui::Combo("Density filter",&state.orbit.filter,ifs?filtersIFS:filtersLight,3);
                        float gamma=float(state.orbit.gamma),exposure=float(state.orbit.exposure);
                        if(ImGui::SliderFloat("Gamma",&gamma,0.1f,3.0f)){state.orbit.gamma=gamma;changed=true;}
                        if(ImGui::SliderFloat("Exposure",&exposure,0.1f,5.0f)){state.orbit.exposure=exposure;changed=true;}
                        if(ifs){
                            changed|=ImGui::Checkbox("Peak normalization",&state.orbit.ifsPeakTone);
                            if(ImGui::IsItemHovered())ImGui::SetTooltip("Normalize to the brightest density instead of a percentile; disables vibrancy.");
                            if(!state.orbit.ifsPeakTone){
                                float white=100*state.orbit.whitePercentile,vibrancy=state.orbit.vibrancy;
                                if(ImGui::SliderFloat("White percentile",&white,50,100,"%.2f%%")){state.orbit.whitePercentile=white/100;changed=true;}
                                if(ImGui::SliderFloat("Vibrancy",&vibrancy,0,1)){state.orbit.vibrancy=vibrancy;changed=true;}
                            }
                        }
                        ImGui::TreePop();
                    }
                    changed|=ImGui::InputScalar("Seed",ImGuiDataType_U32,&state.orbit.seed);
                }
                if(algorithm==0&&state.expressionStorage[0].find("rand")!=std::string::npos)
                    changed|=ImGui::InputScalar("Seed",ImGuiDataType_U32,&state.orbit.seed);
                if(state.exact.fractionBits&&ImGui::TreeNode("Exact camera")){
                    changed|=EditExact("Center X",state,&ExactSettings::x);
                    changed|=EditExact("Center Y",state,&ExactSettings::y);
                    changed|=EditExact("Zoom",state,&ExactSettings::zoom);
                    ImGui::TreePop();
                }
                // Only trigger render on param change if realtime is ON
                if (changed && state.realtimeExpression) state.needsRender = true;

                ImGui::Separator();
                ImGui::Checkbox("Real-time Update", &state.realtimeExpression);
                #ifdef _OPENMP
                if(ImGui::InputInt("CPU threads",&state.cpuThreads,1,2))state.cpuThreads=std::clamp(state.cpuThreads,0,std::max(1,omp_get_num_procs()));
                if(ImGui::IsItemHovered())ImGui::SetTooltip("0 = automatic. Applies to the next render.");
                #endif
                if(ImGui::TreeNode("Preview cache")){
                    auto stats=previewCache.stats();
                    bool enabled=stats.enabled;
                    if(ImGui::Checkbox("Reuse previews",&enabled)){previewCache.setEnabled(enabled);memoryRelease.noteWork();}
                    ImGui::SameLine();
                    if(ImGui::Button("Clear cache")){previewCache.clear();memoryRelease.noteWork();}
                    stats=previewCache.stats();
                    ImGui::Text("%.1f / 32 MiB",double(stats.rawBytes+stats.imageBytes)/(1024*1024));
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("Completed preview data only. Does not affect full PNG renders.");
                    ImGui::TreePop();
                }

            }

            if(ImGui::CollapsingHeader("RESOLUTION")){
                if(ResolutionControls(state))state.needsRender=true;
            }

            const char* labels[] = {
                "Real", "i", "j", "k", "l", "m", "n", "o"
            };

            if (ImGui::CollapsingHeader("CONSTANTS")) {
                bool changed = false;
                bool fixedC=state.render_type==RenderType::IFS?state.orbit.ifsUsesFixedC():state.isJulia;

                // --- C ---
                ImGui::TextUnformatted("Constant (C)");
                ImGui::Separator();

                if (fixedC) {
                    // Julia: full C is editable
                    for (int i = 0; i < state.mode; i++) {
                        char l[32];
                        snprintf(l, sizeof(l), "C.%s", labels[i]);
                        if(state.exact.fractionBits){changed|=EditExact(l,state,nullptr,i,false);}
                        else if(DragNative(l,state,state.juliaC[i],state.exact.c[i])){state.exact.c[i].clear();changed=true;}
                    }
                } else {
                    // Mandelbrot: only higher dimensions are editable
                    ImGui::TextDisabled("C.real and C.i come from sample position");

                    for (int i = 2; i < state.mode; i++) {
                        char l[32];
                        snprintf(l, sizeof(l), "C.%s", labels[i]);
                        if(state.exact.fractionBits){changed|=EditExact(l,state,nullptr,i,false);}
                        else if(DragNative(l,state,state.juliaC[i],state.exact.c[i])){state.exact.c[i].clear();changed=true;}
                    }
                }

                ImGui::Spacing();

                // --- Z ---
                ImGui::TextUnformatted("Initial Z");
                ImGui::Separator();

                if (fixedC) {
                    // Julia: only higher dimensions editable
                    ImGui::TextDisabled("Z.real and Z.i come from sample position");

                    for (int i = 2; i < state.mode; i++) {
                        char l[32];
                        snprintf(l, sizeof(l), "Z.%s", labels[i]);
                        if(state.exact.fractionBits){changed|=EditExact(l,state,nullptr,i,true);}
                        else if(DragNative(l,state,state.zInit[i],state.exact.z[i])){state.exact.z[i].clear();changed=true;}
                    }
                } else {
                    // Mandelbrot: full Z editable
                    for (int i = 0; i < state.mode; i++) {
                        char l[32];
                        snprintf(l, sizeof(l), "Z.%s", labels[i]);
                        if(state.exact.fractionBits){changed|=EditExact(l,state,nullptr,i,true);}
                        else if(DragNative(l,state,state.zInit[i],state.exact.z[i])){state.exact.z[i].clear();changed=true;}
                    }
                }

                if (changed && state.realtimeExpression)
                    state.needsRender = true;
            }

        if (ImGui::CollapsingHeader("PALETTE", ImGuiTreeNodeFlags_DefaultOpen)) {
            bool palette_changed = false;

            if (state.render_type==RenderType::Normal&&ImGui::Checkbox("Lake", &state.showLake)) palette_changed = true;
            if (state.render_type==RenderType::Normal&&ImGui::Checkbox("Ignore Iter", &state.ignore_it)) palette_changed = true;

            static const char* gradItems[] = {
                "None",
                "Low (4)",
                "Medium (16)",
                "High (64)",
                "Max (256)"
            };

            static const int gradValues[] = {
                0,
                4,
                16,
                64,
                256
            };

            auto gradToIndex = [](int v) {
                switch (v) {
                    case 0:   return 0;
                    case 4:   return 1;
                    case 16:  return 2;
                    case 64:  return 3;
                    case 256: return 4;
                    default:  return 2;
                }
            };

            int outIdx = gradToIndex(state.outGradCount);

            ImGui::SetNextItemWidth(120);

            if (ImGui::Combo(
                "Out Gradient",
                &outIdx,
                gradItems,
                IM_ARRAYSIZE(gradItems)
            )) {
                state.outGradCount = gradValues[outIdx];
                palette_changed = true;
            }

            if(state.render_type==RenderType::Normal){
            int lakeIdx = gradToIndex(state.lakeGradCount);

            ImGui::SetNextItemWidth(120);

            if (ImGui::Combo(
                "Lake Gradient",
                &lakeIdx,
                gradItems,
                IM_ARRAYSIZE(gradItems)
            )) {
                state.lakeGradCount = gradValues[lakeIdx];
                palette_changed = true;
            }

            }
            static const char* paletteSeedItems[] = {
                " Off","  2 ","  3 ","  4 ","  5 ","  6 ","  7 ","  8 ",
                "  9 ","  10","  11","  12","  13","  14","  15","  16",
                "  17","  18","  19","  20","  21","  22","  23","  24",
                "  25","  26","  27","  28","  29","  30","  31","  32"
            };

            int outSeedCombo =
                state.paletteSeedOut <= 1 ?
                0 : state.paletteSeedOut - 1;

            ImGui::SetNextItemWidth(60);
            if (ImGui::Combo(
                "Image Seeds Out",
                &outSeedCombo,
                paletteSeedItems,
                IM_ARRAYSIZE(paletteSeedItems)
            )) {
                state.paletteSeedOut =
                    outSeedCombo == 0 ?
                    0 : outSeedCombo + 1;
            }

            if(state.render_type==RenderType::Normal){
            int lakeSeedCombo =
                state.paletteSeedLake <= 1 ?
                0 : state.paletteSeedLake - 1;

            ImGui::SetNextItemWidth(60);
            if (ImGui::Combo(
                "Image Seeds Lake",
                &lakeSeedCombo,
                paletteSeedItems,
                IM_ARRAYSIZE(paletteSeedItems)
            )) {
                state.paletteSeedLake =
                    lakeSeedCombo == 0 ?
                    0 : lakeSeedCombo + 1;
            }

            }
            ImGui::TextDisabled(
                "Drop or select image here to extract palette"
            );
            if (ImGui::Button("EXTRACT PALETTE", ImVec2(bw, 30))) {
                static const SDL_DialogFileFilter imgFilters[] = {
                    { "Image Files", "png;jpg;jpeg;bmp" }
                };

                SDL_ShowOpenFileDialog(
                    OpenFileCallback,
                    reinterpret_cast<void*>(static_cast<uintptr_t>(PendingAction::ExtractPalette)), // Pass action type
                    g_window,
                    imgFilters,
                    SDL_arraysize(imgFilters),
                    nullptr,
                    false
                );
            }
            ImGui::Separator();

            ImGui::Text("Outside Seeds");
            ImGui::SameLine();

            if (state.seedOut.size() < 32) {
                if (ImGui::SmallButton("+##out")) {
                    uint32_t c =
                        state.seedOut.empty()
                        ? 0xFFFFFF
                        : state.seedOut.back();

                    state.seedOut.push_back(c);

                    palette_changed = true;
                }
            }

            ImGui::SameLine();

            if (state.seedOut.size() > 2) {
                if (ImGui::SmallButton("-##out")) {
                    state.seedOut.pop_back();
                    palette_changed = true;
                }
            }
            ImGui::Spacing();
            for (int i = 0; i < (int)state.seedOut.size(); i++) {
                ImGui::PushID(i);

                float c[3] = {
                    ((state.seedOut[i] >> 16) & 0xFF) / 255.f,
                    ((state.seedOut[i] >> 8) & 0xFF) / 255.f,
                    (state.seedOut[i] & 0xFF) / 255.f
                };

                if (ImGui::ColorEdit3(
                    "##o",
                    c,
                    ImGuiColorEditFlags_NoInputs
                )) {
                    state.seedOut[i] =
                        ((int)(c[0] * 255) << 16) |
                        ((int)(c[1] * 255) << 8)  |
                        (int)(c[2] * 255);

                    palette_changed = true;
                }

                if ((i + 1) % 8 != 0)
                    ImGui::SameLine();

                ImGui::PopID();
            }

            ImGui::Spacing();

            if(state.render_type==RenderType::Normal){
            ImGui::Text("Lake Seeds");
            ImGui::SameLine();

            if (state.seedLake.size() < 32) {
                if (ImGui::SmallButton("+##lake")) {
                    uint32_t c =
                        state.seedLake.empty()
                        ? 0xFFFFFF
                        : state.seedLake.back();

                    state.seedLake.push_back(c);

                    palette_changed = true;
                }
            }

            ImGui::SameLine();

            if (state.seedLake.size() > 2) {
                if (ImGui::SmallButton("-##lake")) {
                    state.seedLake.pop_back();
                    palette_changed = true;
                }
            }
            ImGui::Spacing();
            for (int i = 0; i < (int)state.seedLake.size(); i++) {
                ImGui::PushID(100 + i);

                float c[3] = {
                    ((state.seedLake[i] >> 16) & 0xFF) / 255.f,
                    ((state.seedLake[i] >> 8) & 0xFF) / 255.f,
                    (state.seedLake[i] & 0xFF) / 255.f
                };

                if (ImGui::ColorEdit3(
                    "##l",
                    c,
                    ImGuiColorEditFlags_NoInputs
                )) {
                    state.seedLake[i] =
                        ((int)(c[0] * 255) << 16) |
                        ((int)(c[1] * 255) << 8)  |
                        (int)(c[2] * 255);

                    palette_changed = true;
                }

                if ((i + 1) % 8 != 0)
                    ImGui::SameLine();

                ImGui::PopID();
            }

            ImGui::Spacing();

            }
            if(palette_changed)regenPalettes();
            if (palette_changed && state.realtimeExpression) {
                g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);
                state.needsRender = true;
            }
        }

            ImGui::EndChild();

            ImGui::Separator();
            float bw_footer = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;

            ImGui::Text("Export: %d x %d",state.renderWidth*state.renderResMultiplier,state.renderHeight*state.renderResMultiplier);
            ImGui::BeginDisabled(!hasDisplayed);
            if(ImGui::Button("SAVE PREVIEW",ImVec2(bw_footer,24))&&hasDisplayed){
                if(g_runtime.saveThread.joinable())g_runtime.saveThread.join();
                g_runtime.saveTask.active=true;g_runtime.saveStopFlag=false;
                memoryRelease.noteWork();
                try{g_runtime.saveThread=std::thread([pixels=displayedPixels,snapshot=displayedState,img_folder](){
                    try{
                        auto file=MakeTimestampFilename(img_folder);
                        if(!save_png_with_json(file,*pixels,snapshot.renderWidth,snapshot.renderHeight,SaveState(snapshot,file)))throw std::runtime_error("preview PNG save failed");
                        g_runtime.saveTask.filename=file;
                    }catch(const std::exception& e){g_runtime.setError(e.what());}
                    g_runtime.saveTask.active=false;
                });}catch(const std::exception& e){g_runtime.saveTask.active=false;g_runtime.setError(e.what());}
            }
            ImGui::EndDisabled();
            if(hasDisplayed&&ImGui::IsItemHovered())ImGui::SetTooltip("Save displayed %d x %d image, with its original parameters",displayedState.renderWidth,displayedState.renderHeight);

            ImGui::SameLine();
            if(g_runtime.isAsyncRendering||(state.needsRender&&inputError.empty())){
                if(ImGui::Button("STOP PREVIEW",ImVec2(bw_footer,24))){state.needsRender=false;g_runtime.renderStopFlag=true;}
            }else{
                ImGui::BeginDisabled(!inputError.empty());
                if(ImGui::Button("RENDER PREVIEW",ImVec2(bw_footer,24)))state.needsRender=true;
                ImGui::EndDisabled();
            }

            ImGui::BeginDisabled(!inputError.empty());
            if (ImGui::Button("SAVE PNG", ImVec2(bw_footer, 40))) {
                if (!g_runtime.saveTask.active) {
                    g_runtime.saveTask.active = true;

                    g_runtime.renderStopFlag.store(true, std::memory_order_relaxed);
                    if (g_runtime.renderThread.joinable()) {
                        g_runtime.renderThread.join();
                    }

                    if (g_runtime.saveThread.joinable()) {
                        g_runtime.saveThread.join();
                    }

                    g_runtime.saveStopFlag.store(false, std::memory_order_relaxed);

                    memoryRelease.noteWork();
                    try{g_runtime.saveThread = std::thread(
                        SavePNGThread,
                        palOut, palLake,
                        state.renderWidth * state.renderResMultiplier,
                        state.renderHeight * state.renderResMultiplier,
                        state,
                        std::ref(g_runtime),
                        img_folder
                    );}catch(const std::exception& e){g_runtime.saveTask.active=false;g_runtime.setError(e.what());}
                }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.3f, 0, 0, 1));
            if (ImGui::Button("QUIT", ImVec2(bw_footer, 40))) {
                done = true;
            }
            ImGui::PopStyleColor();

            ImGui::End();
        }

        ImGui::Render();
        SDL_SetRenderDrawColorFloat(g_renderer, 0.02f, 0.02f, 0.03f, 1.0f);
        SDL_RenderClear(g_renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
        SDL_RenderPresent(g_renderer);

        uint64_t frameEnd = SDL_GetTicks();
        uint32_t elapsed = (uint32_t)(frameEnd - frameStart);
        if (elapsed < FRAME_TARGET_MS) {
            SDL_Delay(FRAME_TARGET_MS - elapsed);
        }
    }
    CleanupAndExit();
    return 0;
}







