// Desktop platform layer (macOS today; Windows/Linux later).
// The ONLY file that knows about GLFW and OS window handles.

#include <cstdio>
#include <filesystem>
#include <string>

#if defined(__APPLE__)
// Declared manually: <mach-o/dyld.h> pulls in <mach-o/loader.h>, which defines
// PLATFORM_IOS/PLATFORM_TVOS/... and collides with Diligent's platform macros.
extern "C" int _NSGetExecutablePath(char* buf, uint32_t* bufsize);
#endif

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "App/Application.h"

#if PLATFORM_MACOS && DEMO_HAS_VULKAN
#    include "Platform/Desktop/MetalLayer.h"
#endif

namespace
{

struct WindowState
{
    Application* App       = nullptr;
    bool         Dragging  = false;
    double       LastX     = 0;
    double       LastY     = 0;
};

std::filesystem::path ExecutableDir()
{
#if defined(__APPLE__)
    char     buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0)
        return std::filesystem::canonical(buf).parent_path();
#endif
    return std::filesystem::current_path();
}

void OnFramebufferSize(GLFWwindow* window, int width, int height)
{
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    if (width > 0 && height > 0)
        state->App->Resize(static_cast<Diligent::Uint32>(width), static_cast<Diligent::Uint32>(height));
}

void OnMouseButton(GLFWwindow* window, int button, int action, int /*mods*/)
{
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    if (button == GLFW_MOUSE_BUTTON_LEFT)
    {
        state->Dragging = (action == GLFW_PRESS);
        glfwGetCursorPos(window, &state->LastX, &state->LastY);
    }
}

void OnCursorPos(GLFWwindow* window, double x, double y)
{
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    if (state->Dragging)
        state->App->OnOrbit(static_cast<float>(x - state->LastX), static_cast<float>(y - state->LastY));
    state->LastX = x;
    state->LastY = y;
}

void OnContentScale(GLFWwindow* window, float /*xscale*/, float /*yscale*/)
{
#if PLATFORM_MACOS && DEMO_HAS_VULKAN
    UpdateMetalLayerScale(window); // no-op for GL windows
#else
    (void)window;
#endif
}

void OnScroll(GLFWwindow* window, double /*dx*/, double dy)
{
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    state->App->OnZoom(static_cast<float>(dy));
}

void OnKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/)
{
    if (action != GLFW_PRESS)
        return;
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    if (key == GLFW_KEY_ESCAPE)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    else if (key == GLFW_KEY_R)
        state->App->OnResetCamera();
}

} // namespace

int main(int argc, char** argv)
{
    const std::filesystem::path assets = ExecutableDir() / "Assets";

    AppConfig config;
    config.ModelPath          = (assets / "Models/DamagedHelmet/DamagedHelmet.gltf").string();
    config.EnvironmentMapPath = (assets / "Textures/papermill.ktx").string();

    // Usage: DiligentSceneDemo [model.gltf|.glb] [--mode vk|gl] [--frames N] [--screenshot out.png] [--orbit DX]
    //   --mode vk|gl        graphics backend (default: vk if built, else gl)
    //   --frames N          close the window after N frames (smoke tests / CI)
    //   --screenshot PATH   save the last frame (needs --frames) as PNG
    //   --orbit DX          orbit the camera by DX pixels before rendering
#if DEMO_HAS_VULKAN
    std::string mode = "vk";
#else
    std::string mode = "gl";
#endif
    long        maxFrames = -1;
    std::string screenshotPath;
    float       initialOrbit = 0;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--mode" && i + 1 < argc)
            mode = argv[++i];
        else if (arg == "--frames" && i + 1 < argc)
            maxFrames = std::stol(argv[++i]);
        else if (arg == "--screenshot" && i + 1 < argc)
            screenshotPath = argv[++i];
        else if (arg == "--orbit" && i + 1 < argc)
            initialOrbit = std::stof(argv[++i]);
        else
            config.ModelPath = arg;
    }

    const bool useGL = (mode == "gl");
#if !DEMO_HAS_VULKAN
    if (!useGL)
    {
        std::fprintf(stderr, "Vulkan backend not built (configure with -DDEMO_MACOS_VULKAN=ON)\n");
        return 1;
    }
#endif
    if (!useGL && mode != "vk")
    {
        std::fprintf(stderr, "Unknown --mode '%s' (expected vk or gl)\n", mode.c_str());
        return 1;
    }

    glfwSetErrorCallback([](int code, const char* desc) { std::fprintf(stderr, "GLFW error %d: %s\n", code, desc); });
    if (!glfwInit())
        return 1;

    if (useGL)
    {
        // OpenGL 4.1 core is the maximum on macOS.
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
        // Diligent's GL swap chain renders into the default framebuffer, so its
        // depth buffer comes from the context's pixel format: request one.
        glfwWindowHint(GLFW_DEPTH_BITS, 24);
        glfwWindowHint(GLFW_STENCIL_BITS, 8);
    }
    else
    {
        // Vulkan: no client API; Diligent creates the surface and swap chain.
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    }

    const char* title  = useGL ? "Diligent Scene Demo (OpenGL)" : "Diligent Scene Demo (Vulkan)";
    GLFWwindow* window = glfwCreateWindow(1280, 720, title, nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    if (useGL)
    {
        glfwMakeContextCurrent(window);
        glfwSwapInterval(1);
    }

    int fbWidth = 0, fbHeight = 0;
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight); // pixels (Retina-aware)

    RendererCreateInfo rendererCI;
    rendererCI.Width              = static_cast<Diligent::Uint32>(fbWidth);
    rendererCI.Height             = static_cast<Diligent::Uint32>(fbHeight);
    rendererCI.EnvironmentMapPath = config.EnvironmentMapPath;
    if (useGL)
    {
        // Diligent attaches to the current GL context; no native handle needed.
        rendererCI.DeviceType       = Diligent::RENDER_DEVICE_TYPE_GL;
        rendererCI.PlatformPresents = true; // we call glfwSwapBuffers below
    }
    else
    {
        rendererCI.DeviceType = Diligent::RENDER_DEVICE_TYPE_VULKAN;
#if PLATFORM_MACOS && DEMO_HAS_VULKAN
        rendererCI.Window.pNSView = AttachMetalLayer(window);
#endif
    }

    int exitCode = 0;
    {
        Application app;
        WindowState state{&app};
        glfwSetWindowUserPointer(window, &state);

        if (app.Initialize(rendererCI, config))
        {
            glfwSetFramebufferSizeCallback(window, OnFramebufferSize);
            glfwSetWindowContentScaleCallback(window, OnContentScale);
            glfwSetMouseButtonCallback(window, OnMouseButton);
            glfwSetCursorPosCallback(window, OnCursorPos);
            glfwSetScrollCallback(window, OnScroll);
            glfwSetKeyCallback(window, OnKey);

            app.OnOrbit(initialOrbit, 0);

            double prevTime   = glfwGetTime();
            long   frameCount = 0;
            while (!glfwWindowShouldClose(window))
            {
                if (maxFrames >= 0 && frameCount++ >= maxFrames)
                    break;

                glfwPollEvents();

                int w = 0, h = 0;
                glfwGetFramebufferSize(window, &w, &h);
                if (w == 0 || h == 0) // minimized
                {
                    glfwWaitEvents();
                    continue;
                }

                if (!screenshotPath.empty() && frameCount == maxFrames)
                    app.RequestScreenshot(screenshotPath);

                const double now = glfwGetTime();
                app.Frame(now - prevTime);
                prevTime = now;

                if (useGL)
                    glfwSwapBuffers(window);
            }
        }
        else
        {
            std::fprintf(stderr, "Failed to initialize application\n");
            exitCode = 1;
        }

        // Detach callbacks before the Application goes away.
        glfwSetWindowUserPointer(window, nullptr);
        glfwSetFramebufferSizeCallback(window, nullptr);
        glfwSetWindowContentScaleCallback(window, nullptr);
        glfwSetMouseButtonCallback(window, nullptr);
        glfwSetCursorPosCallback(window, nullptr);
        glfwSetScrollCallback(window, nullptr);
        glfwSetKeyCallback(window, nullptr);

        app.Shutdown(); // explicit: GPU objects die while the window/GL context is still alive
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
