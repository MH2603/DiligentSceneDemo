// Web platform layer (Emscripten). The ONLY file that knows about the browser.
//
// The page (Web/shell.html) picks the API and starts the module with
// Module.arguments = ["--mode", "gl" | "wgpu"]. For WebGPU it also creates the
// GPUDevice in JavaScript first (Module.preinitializedWebGPUDevice), because
// device creation is asynchronous and must finish before main() runs.
//
// The browser owns the loop: main() registers a per-frame callback and
// returns control; there is no blocking while-loop like on desktop.

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include <emscripten.h>
#include <emscripten/html5.h>

#include "App/Application.h"

namespace
{

constexpr const char* kCanvas = "#canvas";

struct WebState
{
    std::unique_ptr<Application> App;
    bool                         Dragging    = false;
    long                         FrameCount  = 0;
    double                       PrevTimeMs  = 0;
};

// Lives for the whole page lifetime: main() returns before the first frame.
WebState g_State;

// Canvas backing store in physical pixels; CSS size = window inner size.
void ResizeCanvasToWindow(int& width, int& height)
{
    double cssW = 0, cssH = 0;
    emscripten_get_element_css_size(kCanvas, &cssW, &cssH);
    const double dpr = emscripten_get_device_pixel_ratio();
    width            = static_cast<int>(std::lround(cssW * dpr));
    height           = static_cast<int>(std::lround(cssH * dpr));
    emscripten_set_canvas_element_size(kCanvas, width, height);
}

void Frame(void*)
{
    const double now = emscripten_get_now();
    const double dt  = g_State.PrevTimeMs > 0 ? (now - g_State.PrevTimeMs) * 1e-3 : 0.0;
    g_State.PrevTimeMs = now;

    g_State.App->Frame(dt);

    // Readiness signal for humans and automated tests (see README).
    if (++g_State.FrameCount == 30)
        EM_ASM({ if (Module['onAppReady']) Module['onAppReady'](); });
}

EM_BOOL OnResize(int, const EmscriptenUiEvent*, void*)
{
    int w = 0, h = 0;
    ResizeCanvasToWindow(w, h);
    if (w > 0 && h > 0)
        g_State.App->Resize(static_cast<Diligent::Uint32>(w), static_cast<Diligent::Uint32>(h));
    return EM_TRUE;
}

EM_BOOL OnMouse(int eventType, const EmscriptenMouseEvent* e, void*)
{
    switch (eventType)
    {
        case EMSCRIPTEN_EVENT_MOUSEDOWN:
            if (e->button == 0) g_State.Dragging = true;
            break;
        case EMSCRIPTEN_EVENT_MOUSEUP:
            if (e->button == 0) g_State.Dragging = false;
            break;
        case EMSCRIPTEN_EVENT_MOUSEMOVE:
            // CSS pixels, same scale as desktop window coordinates.
            if (g_State.Dragging)
                g_State.App->OnOrbit(static_cast<float>(e->movementX), static_cast<float>(e->movementY));
            break;
    }
    return EM_TRUE;
}

EM_BOOL OnWheel(int, const EmscriptenWheelEvent* e, void*)
{
    // Browsers: positive deltaY = scroll down = zoom out. Normalize to "steps".
    double steps = e->deltaY;
    if (e->deltaMode == DOM_DELTA_PIXEL)
        steps /= 100.0;
    else if (e->deltaMode == DOM_DELTA_PAGE)
        steps *= 3.0;
    g_State.App->OnZoom(static_cast<float>(-steps));
    return EM_TRUE; // prevent page scroll
}

EM_BOOL OnKey(int, const EmscriptenKeyboardEvent* e, void*)
{
    if (std::string{e->key} == "r" || std::string{e->key} == "R")
    {
        g_State.App->OnResetCamera();
        return EM_TRUE;
    }
    return EM_FALSE;
}

const char* OnBeforeUnload(int, const void*, void*)
{
    // Best effort: release GPU objects while the context is still alive.
    emscripten_cancel_main_loop();
    if (g_State.App)
    {
        g_State.App->Shutdown();
        g_State.App.reset();
    }
    return nullptr; // no "leave page?" prompt
}

void Fail(const char* message)
{
    std::fprintf(stderr, "%s\n", message);
    EM_ASM({ if (Module['onAppError']) Module['onAppError'](UTF8ToString($0)); }, message);
}

} // namespace

int main(int argc, char** argv)
{
    std::string mode = "gl";
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string{argv[i]} == "--mode")
            mode = argv[i + 1];

    AppConfig config;
    config.ModelPath          = "/Assets/Models/DamagedHelmet/DamagedHelmet.gltf"; // --preload-file
    config.EnvironmentMapPath = "/Assets/Textures/papermill.ktx";

    int width = 0, height = 0;
    ResizeCanvasToWindow(width, height);

    RendererCreateInfo rendererCI;
    rendererCI.Window.pCanvasId   = kCanvas;
    rendererCI.Width              = static_cast<Diligent::Uint32>(width);
    rendererCI.Height             = static_cast<Diligent::Uint32>(height);
    rendererCI.EnvironmentMapPath = config.EnvironmentMapPath;
    if (mode == "wgpu")
    {
        rendererCI.DeviceType = Diligent::RENDER_DEVICE_TYPE_WEBGPU;
        // WebGPU: Present() is still required (it releases the canvas
        // texture); the browser shows the frame when the callback returns.
        rendererCI.PlatformPresents = false;
    }
    else
    {
        rendererCI.DeviceType = Diligent::RENDER_DEVICE_TYPE_GL;
        // WebGL: the browser composites the canvas after each callback.
        rendererCI.PlatformPresents = true;
    }

    g_State.App = std::make_unique<Application>();
    if (!g_State.App->Initialize(rendererCI, config))
    {
        g_State.App.reset();
        Fail("Failed to initialize application");
        return 1;
    }

    emscripten_set_mousedown_callback(kCanvas, nullptr, EM_TRUE, OnMouse);
    emscripten_set_mouseup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnMouse); // release outside canvas
    emscripten_set_mousemove_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnMouse);
    emscripten_set_wheel_callback(kCanvas, nullptr, EM_TRUE, OnWheel);
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnKey);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnResize);
    emscripten_set_beforeunload_callback(nullptr, OnBeforeUnload);

    // fps = 0 -> requestAnimationFrame. simulate_infinite_loop = false:
    // main() returns normally and g_State keeps everything alive.
    emscripten_set_main_loop_arg(Frame, nullptr, 0, false);
    return 0;
}
