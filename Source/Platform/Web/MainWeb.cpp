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
#include <vector>

#include <emscripten.h>
#include <emscripten/heap.h>
#include <emscripten/html5.h>

#include "App/Application.h"
#include "imgui.h" // ImGuiKey values for Application::OnKey

namespace
{

constexpr const char* kCanvas = "#canvas";

struct WebState
{
    std::unique_ptr<Application> App;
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
    // targetX/Y are CSS pixels relative to the canvas; the app wants canvas pixels.
    const double dpr = emscripten_get_device_pixel_ratio();
    g_State.App->OnPointerMove(static_cast<float>(e->targetX * dpr), static_cast<float>(e->targetY * dpr));
    // DOM buttons: 0 left, 1 middle, 2 right -> app: 0 primary, 1 right, 2 middle.
    const int button = e->button == 1 ? 2 : (e->button == 2 ? 1 : e->button);
    if (eventType == EMSCRIPTEN_EVENT_MOUSEDOWN)
        g_State.App->OnPointerButton(button, true);
    else if (eventType == EMSCRIPTEN_EVENT_MOUSEUP)
        g_State.App->OnPointerButton(button, false);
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
    g_State.App->OnWheel(static_cast<float>(-steps));
    return EM_TRUE; // prevent page scroll
}

ImGuiKey ToImGuiKey(const std::string& key)
{
    if (key.size() == 1)
    {
        const char c = key[0];
        if (c >= 'a' && c <= 'z') return static_cast<ImGuiKey>(ImGuiKey_A + (c - 'a'));
        if (c >= 'A' && c <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + (c - 'A'));
        if (c >= '0' && c <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + (c - '0'));
        if (c == ' ') return ImGuiKey_Space;
        if (c == '-') return ImGuiKey_Minus;
        if (c == '.') return ImGuiKey_Period;
        return ImGuiKey_None;
    }
    static const struct { const char* Name; ImGuiKey Key; } kNamed[] = {
        {"Tab", ImGuiKey_Tab}, {"ArrowLeft", ImGuiKey_LeftArrow}, {"ArrowRight", ImGuiKey_RightArrow},
        {"ArrowUp", ImGuiKey_UpArrow}, {"ArrowDown", ImGuiKey_DownArrow}, {"PageUp", ImGuiKey_PageUp},
        {"PageDown", ImGuiKey_PageDown}, {"Home", ImGuiKey_Home}, {"End", ImGuiKey_End},
        {"Delete", ImGuiKey_Delete}, {"Backspace", ImGuiKey_Backspace}, {"Enter", ImGuiKey_Enter},
        {"Escape", ImGuiKey_Escape}, {"Control", ImGuiKey_LeftCtrl}, {"Shift", ImGuiKey_LeftShift},
        {"Alt", ImGuiKey_LeftAlt}, {"Meta", ImGuiKey_LeftSuper},
    };
    for (const auto& k : kNamed)
        if (key == k.Name)
            return k.Key;
    return ImGuiKey_None;
}

EM_BOOL OnKey(int eventType, const EmscriptenKeyboardEvent* e, void*)
{
    const bool down = eventType == EMSCRIPTEN_EVENT_KEYDOWN;
    Application& app = *g_State.App;
    app.OnKey(ImGuiKey_ModCtrl, e->ctrlKey);
    app.OnKey(ImGuiKey_ModShift, e->shiftKey);
    app.OnKey(ImGuiKey_ModAlt, e->altKey);
    app.OnKey(ImGuiKey_ModSuper, e->metaKey);
    const std::string key = e->key;
    app.OnKey(ToImGuiKey(key), down);
    // Printable single-byte characters become text input (enough for numeric fields).
    if (down && key.size() == 1 && !e->ctrlKey && !e->metaKey)
        app.OnText(static_cast<unsigned char>(key[0]));
    // Keep browser shortcuts (reload, devtools) working; swallow the rest.
    return (e->ctrlKey || e->metaKey) ? EM_FALSE : EM_TRUE;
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
    AppConfig config;
    config.AssetRoot = "/Assets/"; // --preload-file mount point
    config.UIScale   = static_cast<float>(emscripten_get_device_pixel_ratio());
    config.QueryMemoryBytes = [] { return static_cast<uint64_t>(emscripten_get_heap_size()); };
    config.MemoryLabel      = "WASM heap";

    // Page passes --mode plus ?args=… (shared app flags, see App/AppArgs.h).
    std::string                    mode = "gl";
    const std::vector<std::string> rest = ParseAppArgs(std::vector<std::string>(argv + 1, argv + argc), config);
    for (size_t i = 0; i + 1 < rest.size(); ++i)
        if (rest[i] == "--mode")
            mode = rest[i + 1];


    int width = 0, height = 0;
    ResizeCanvasToWindow(width, height);

    RendererCreateInfo rendererCI;
    rendererCI.Window.pCanvasId   = kCanvas;
    rendererCI.Width              = static_cast<Diligent::Uint32>(width);
    rendererCI.Height             = static_cast<Diligent::Uint32>(height);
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
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnKey);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnResize);
    emscripten_set_beforeunload_callback(nullptr, OnBeforeUnload);

    // fps = 0 -> requestAnimationFrame. simulate_infinite_loop = false:
    // main() returns normally and g_State keeps everything alive.
    emscripten_set_main_loop_arg(Frame, nullptr, 0, false);
    return 0;
}
