#pragma once
#include <atomic>
#include <thread>
#include <cstdint>
#include <vector>
#include <string>
#include <mutex>
#include <memory>
#include "app_state.h"

struct SaveTask {
    std::atomic<bool> active{false};
    std::string filename;
};

struct RuntimeState {
    std::thread renderThread;
    std::thread saveThread;

    std::atomic<bool> isAsyncRendering{false};
    std::atomic<bool> renderStopFlag{false};
    std::atomic<bool> saveStopFlag{false};
    std::atomic<bool> renderBufferReady{false};

    std::shared_ptr<const std::vector<uint8_t>> asyncRgbaBuf;
    AppState renderedState;
    int renderedW=1, renderedH=1;
    std::mutex errorMutex,renderBufferMutex;
    std::string renderError;
    struct PreviewError {std::string message,key;};
    PreviewError previewError;
    void setError(const std::string& e){std::lock_guard lock(errorMutex);renderError=e;}
    void setPreviewError(const std::string& e,const std::string& key){std::lock_guard lock(errorMutex);previewError={e,key};}
    PreviewError takePreviewError(){std::lock_guard lock(errorMutex);PreviewError e;std::swap(e,previewError);return e;}
    std::string takeError(){std::lock_guard lock(errorMutex);std::string e; e.swap(renderError);return e;}


    SaveTask saveTask;

    std::atomic<double> lastInteractionTime{0.0};
    std::atomic<double> lastGenTime{0.0};
};