// Android platform layer (NativeActivity + android_native_app_glue).
// The ONLY file that knows about the Android activity, window and input.
//
// Lifecycle (the part that makes Android different from desktop):
//   APP_CMD_INIT_WINDOW  first time  -> create device + load scene
//                        afterwards  -> recreate surface only (GPU data kept)
//   APP_CMD_TERM_WINDOW              -> release surface (window is going away)
//   APP_CMD_DESTROY / loop exit      -> full shutdown
//
// Launch with a backend:  adb shell am start -n <pkg>/android.app.NativeActivity --es mode gl|vk

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include <unistd.h>

#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>

#include "App/Application.h"
#include "Platforms/Android/interface/AndroidFileSystem.hpp"
#if DEMO_HAS_GL
#    include "Graphics/GraphicsEngineOpenGL/interface/EngineFactoryOpenGL.h"
#endif
#if DEMO_HAS_VULKAN
#    include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
#endif

namespace
{

constexpr const char* kTag = "DiligentSceneDemo";
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, kTag, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, kTag, __VA_ARGS__)

struct AndroidState
{
    std::unique_ptr<Application> App;
    Diligent::RENDER_DEVICE_TYPE DeviceType = Diligent::RENDER_DEVICE_TYPE_UNDEFINED;
    bool                         Failed     = false; // init failed: stop rendering
    bool                         Visible    = false; // has window + resumed

    // Touch: 1 finger = primary pointer (UI, or orbit in the viewport), 2 fingers = pinch zoom.
    int   ActivePointers = 0;
    float LastPinchDist  = 0;
    std::string Args;        // intent extra "args" (shared app flags, e.g. "--scene empty")
    float Density        = 1; // px per dp: the UI scale, so UI and gestures have the same physical size everywhere
};

// Reads the "mode" string extra from the launching Intent via JNI.
std::string GetIntentStringExtra(ANativeActivity* activity, const char* name)
{
    JNIEnv* env = nullptr;
    activity->vm->AttachCurrentThread(&env, nullptr);
    std::string result;

    jobject   act       = activity->clazz;
    jclass    actClass  = env->GetObjectClass(act);
    jobject   intent    = env->CallObjectMethod(act, env->GetMethodID(actClass, "getIntent", "()Landroid/content/Intent;"));
    jclass    intClass  = env->GetObjectClass(intent);
    jmethodID getExtra  = env->GetMethodID(intClass, "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;");
    jstring   key       = env->NewStringUTF(name);
    auto      value     = static_cast<jstring>(env->CallObjectMethod(intent, getExtra, key));
    if (value != nullptr)
    {
        const char* chars = env->GetStringUTFChars(value, nullptr);
        result            = chars;
        env->ReleaseStringUTFChars(value, chars);
        env->DeleteLocalRef(value);
    }
    env->DeleteLocalRef(key);
    env->DeleteLocalRef(intClass);
    env->DeleteLocalRef(intent);
    env->DeleteLocalRef(actClass);

    activity->vm->DetachCurrentThread();
    return result;
}

void InitFileSystem(ANativeActivity* activity, Diligent::RENDER_DEVICE_TYPE type)
{
    // Assets live inside the APK (Assets/ is the APK assets root); Diligent's
    // file API reads them through AAssetManager.
    AAssetManager* am = activity->assetManager;
#if DEMO_HAS_GL
    if (type == Diligent::RENDER_DEVICE_TYPE_GL)
        Diligent::GetEngineFactoryOpenGL()->InitAndroidFileSystem(am, nullptr, activity->internalDataPath);
#endif
#if DEMO_HAS_VULKAN
    if (type == Diligent::RENDER_DEVICE_TYPE_VULKAN)
        Diligent::GetEngineFactoryVk()->InitAndroidFileSystem(am, nullptr, activity->internalDataPath);
#endif
    Diligent::AndroidFileSystem::Init(am, nullptr, activity->internalDataPath);
}

uint64_t ResidentMemoryBytes()
{
    // /proc/self/statm: size resident shared text lib data dt (in pages)
    unsigned long size = 0, resident = 0;
    if (FILE* f = std::fopen("/proc/self/statm", "r"))
    {
        if (std::fscanf(f, "%lu %lu", &size, &resident) != 2)
            resident = 0;
        std::fclose(f);
    }
    return static_cast<uint64_t>(resident) * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
}

void OnWindowCreated(android_app* app, AndroidState& s)
{
    Diligent::NativeWindow window;
    window.pAWindow = app->window;

    if (s.App) // returning from background / rotation-free surface recreation
    {
        if (!s.App->OnSurfaceRestored(window))
            LOGE("Failed to recreate surface");
        return;
    }

    InitFileSystem(app->activity, s.DeviceType);

    AppConfig config;
    config.AssetRoot = ""; // APK assets root == Assets/
    config.UIScale   = s.Density;
    config.QueryMemoryBytes = ResidentMemoryBytes;
    config.MemoryLabel      = "Resident";
    ParseAppArgs(SplitArgs(s.Args), config); // intent extra "args": shared app flags

    RendererCreateInfo ci;
    ci.DeviceType         = s.DeviceType;
    ci.Window             = window;
    ci.Width              = static_cast<Diligent::Uint32>(ANativeWindow_getWidth(app->window));
    ci.Height             = static_cast<Diligent::Uint32>(ANativeWindow_getHeight(app->window));
    ci.PlatformPresents   = false; // Diligent presents (eglSwapBuffers / vkQueuePresent)

    s.App = std::make_unique<Application>();
    if (!s.App->Initialize(ci, config))
    {
        LOGE("Failed to initialize application");
        s.App.reset();
        s.Failed = true;
        return;
    }
    LOGI("Initialized (%s)", s.DeviceType == Diligent::RENDER_DEVICE_TYPE_VULKAN ? "Vulkan" : "GLES");
}

void HandleCmd(android_app* app, int32_t cmd)
{
    auto& s = *static_cast<AndroidState*>(app->userData);
    switch (cmd)
    {
        case APP_CMD_INIT_WINDOW:
            if (app->window != nullptr && !s.Failed)
            {
                OnWindowCreated(app, s);
                s.Visible = s.App != nullptr;
            }
            break;

        case APP_CMD_TERM_WINDOW:
            // Must release the surface before returning: the window is destroyed after this.
            s.Visible = false;
            if (s.App)
                s.App->OnSurfaceLost();
            break;

        case APP_CMD_PAUSE:
            s.Visible = false;
            break;
        case APP_CMD_RESUME:
            s.Visible = s.App != nullptr && app->window != nullptr;
            break;
    }
}

int32_t HandleInput(android_app* app, AInputEvent* event)
{
    auto& s = *static_cast<AndroidState*>(app->userData);
    if (!s.App || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION)
        return 0;

    const int32_t action  = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    const size_t  count   = AMotionEvent_getPointerCount(event);
    auto          pinchDist = [&] {
        const float dx = AMotionEvent_getX(event, 0) - AMotionEvent_getX(event, 1);
        const float dy = AMotionEvent_getY(event, 0) - AMotionEvent_getY(event, 1);
        return std::sqrt(dx * dx + dy * dy);
    };

    Application& a = *s.App;
    switch (action)
    {
        case AMOTION_EVENT_ACTION_DOWN:
            s.ActivePointers = 1;
            a.OnPointerMove(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0));
            a.OnPointerButton(0, true);
            return 1;

        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            // Second finger: end the one-finger gesture, start pinching.
            if (s.ActivePointers == 1)
                a.OnPointerButton(0, false);
            s.ActivePointers = static_cast<int>(count);
            if (count >= 2)
                s.LastPinchDist = pinchDist();
            return 1;

        case AMOTION_EVENT_ACTION_POINTER_UP:
        {
            s.ActivePointers = static_cast<int>(count) - 1;
            if (s.ActivePointers >= 2)
            {
                s.LastPinchDist = 0; // re-seed on next move with the remaining pair
                return 1;
            }
            // One finger left: continue as a one-finger drag from it.
            const size_t lifted = (AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            const size_t keep = lifted == 0 ? 1 : 0;
            a.OnPointerMove(AMotionEvent_getX(event, keep), AMotionEvent_getY(event, keep));
            a.OnPointerButton(0, true);
            return 1;
        }

        case AMOTION_EVENT_ACTION_MOVE:
            if (s.ActivePointers >= 2 && count >= 2)
            {
                const float d = pinchDist();
                if (s.LastPinchDist > 0 && d > 0)
                    a.OnZoom(std::log(d / s.LastPinchDist) / std::log(1.0f / 0.9f)); // spread = zoom in
                s.LastPinchDist = d;
            }
            else if (s.ActivePointers == 1)
            {
                // Pixels; the app converts to dp with the UI scale.
                a.OnPointerMove(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0));
            }
            return 1;

        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_CANCEL:
            if (s.ActivePointers == 1)
                a.OnPointerButton(0, false);
            s.ActivePointers = 0;
            return 1;
    }
    return 0;
}

} // namespace

void android_main(android_app* app)
{
    AndroidState s;

    const std::string mode = GetIntentStringExtra(app->activity, "mode");
    s.Args                 = GetIntentStringExtra(app->activity, "args");
#if DEMO_HAS_VULKAN
    s.DeviceType = (mode == "gl" || mode == "gles") ? Diligent::RENDER_DEVICE_TYPE_GL : Diligent::RENDER_DEVICE_TYPE_VULKAN;
#else
    s.DeviceType = Diligent::RENDER_DEVICE_TYPE_GL;
#endif
    s.Density = AConfiguration_getDensity(app->config) / 160.0f;
    if (s.Density <= 0)
        s.Density = 1;
    LOGI("Starting, requested mode '%s', args '%s'", mode.c_str(), s.Args.c_str());

    app->userData     = &s;
    app->onAppCmd     = HandleCmd;
    app->onInputEvent = HandleInput;

    auto lastFrame = std::chrono::steady_clock::now();
    while (!app->destroyRequested)
    {
        // Block while not visible (saves battery); poll while rendering.
        int                  events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(s.Visible ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0)
        {
            if (source != nullptr)
                source->process(app, source);
            if (app->destroyRequested)
                break;
        }

        if (s.Visible && s.App)
        {
            // No reliable resize events from native_app_glue (rotation):
            // re-query the surface size every frame; cheap if unchanged.
            s.App->Resize(0, 0);
            const auto now = std::chrono::steady_clock::now();
            double     dt  = std::chrono::duration<double>(now - lastFrame).count();
            lastFrame      = now;
            if (dt <= 0.0 || dt > 0.25) // first frame after resume: don't jump the simulation
                dt = 1.0 / 60.0;
            s.App->Frame(dt);
        }
    }

    LOGI("Shutting down");
    if (s.App)
    {
        s.App->Shutdown();
        s.App.reset();
    }
}
