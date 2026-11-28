// Desktop platform layer (macOS today; Windows/Linux later).
// The ONLY file that knows about GLFW and OS window handles.

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#if defined(__APPLE__)
#    include <mach/mach.h> // task_info: resident memory for the overlay (no mach-o headers)
// Declared manually: <mach-o/dyld.h> pulls in <mach-o/loader.h>, which defines
// PLATFORM_IOS/PLATFORM_TVOS/... and collides with Diligent's platform macros.
extern "C" int _NSGetExecutablePath(char* buf, uint32_t* bufsize);
#endif

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "App/Application.h"
#include "imgui.h" // ImGuiKey values for Application::OnKey

#if PLATFORM_MACOS && DEMO_HAS_VULKAN
#    include "Platform/Desktop/MetalLayer.h"
#endif

namespace
{

struct WindowState
{
    Application* App = nullptr;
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

Application* AppOf(GLFWwindow* window)
{
    auto* state = static_cast<WindowState*>(glfwGetWindowUserPointer(window));
    return state ? state->App : nullptr;
}

// GLFW reports the cursor in window coordinates (points on macOS); the app
// wants render-surface pixels.
void WindowToPixels(GLFWwindow* window, double& x, double& y)
{
    int ww = 0, wh = 0, fw = 0, fh = 0;
    glfwGetWindowSize(window, &ww, &wh);
    glfwGetFramebufferSize(window, &fw, &fh);
    if (ww > 0 && wh > 0)
    {
        x *= static_cast<double>(fw) / ww;
        y *= static_cast<double>(fh) / wh;
    }
}

uint64_t ResidentMemoryBytes()
{
#if defined(__APPLE__)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t      count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
        return info.resident_size;
#endif
    return 0;
}

float ContentScale(GLFWwindow* window)
{
    float sx = 1, sy = 1;
    glfwGetWindowContentScale(window, &sx, &sy);
    return sx > 0 ? sx : 1.0f;
}

ImGuiKey ToImGuiKey(int key)
{
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
        return static_cast<ImGuiKey>(ImGuiKey_A + (key - GLFW_KEY_A));
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        return static_cast<ImGuiKey>(ImGuiKey_0 + (key - GLFW_KEY_0));
    switch (key)
    {
        case GLFW_KEY_TAB: return ImGuiKey_Tab;
        case GLFW_KEY_LEFT: return ImGuiKey_LeftArrow;
        case GLFW_KEY_RIGHT: return ImGuiKey_RightArrow;
        case GLFW_KEY_UP: return ImGuiKey_UpArrow;
        case GLFW_KEY_DOWN: return ImGuiKey_DownArrow;
        case GLFW_KEY_PAGE_UP: return ImGuiKey_PageUp;
        case GLFW_KEY_PAGE_DOWN: return ImGuiKey_PageDown;
        case GLFW_KEY_HOME: return ImGuiKey_Home;
        case GLFW_KEY_END: return ImGuiKey_End;
        case GLFW_KEY_DELETE: return ImGuiKey_Delete;
        case GLFW_KEY_BACKSPACE: return ImGuiKey_Backspace;
        case GLFW_KEY_ENTER: return ImGuiKey_Enter;
        case GLFW_KEY_KP_ENTER: return ImGuiKey_KeypadEnter;
        case GLFW_KEY_ESCAPE: return ImGuiKey_Escape;
        case GLFW_KEY_SPACE: return ImGuiKey_Space;
        case GLFW_KEY_MINUS: return ImGuiKey_Minus;
        case GLFW_KEY_PERIOD: return ImGuiKey_Period;
        case GLFW_KEY_LEFT_CONTROL: return ImGuiKey_LeftCtrl;
        case GLFW_KEY_RIGHT_CONTROL: return ImGuiKey_RightCtrl;
        case GLFW_KEY_LEFT_SHIFT: return ImGuiKey_LeftShift;
        case GLFW_KEY_RIGHT_SHIFT: return ImGuiKey_RightShift;
        case GLFW_KEY_LEFT_ALT: return ImGuiKey_LeftAlt;
        case GLFW_KEY_RIGHT_ALT: return ImGuiKey_RightAlt;
        case GLFW_KEY_LEFT_SUPER: return ImGuiKey_LeftSuper;
        case GLFW_KEY_RIGHT_SUPER: return ImGuiKey_RightSuper;
        default: return ImGuiKey_None;
    }
}

void OnFramebufferSize(GLFWwindow* window, int width, int height)
{
    if (width > 0 && height > 0)
        AppOf(window)->Resize(static_cast<Diligent::Uint32>(width), static_cast<Diligent::Uint32>(height));
}

void OnMouseButton(GLFWwindow* window, int button, int action, int /*mods*/)
{
    // GLFW: 0 left, 1 right, 2 middle — same convention as the app.
    AppOf(window)->OnPointerButton(button, action == GLFW_PRESS);
}

void OnCursorPos(GLFWwindow* window, double x, double y)
{
    WindowToPixels(window, x, y);
    AppOf(window)->OnPointerMove(static_cast<float>(x), static_cast<float>(y));
}

void OnContentScale(GLFWwindow* window, float /*xscale*/, float /*yscale*/)
{
#if PLATFORM_MACOS && DEMO_HAS_VULKAN
    UpdateMetalLayerScale(window); // no-op for GL windows
#endif
    AppOf(window)->SetUIScale(ContentScale(window));
}

void OnScroll(GLFWwindow* window, double /*dx*/, double dy)
{
    AppOf(window)->OnWheel(static_cast<float>(dy));
}

void OnKey(GLFWwindow* window, int key, int /*scancode*/, int action, int mods)
{
    if (action == GLFW_REPEAT)
        action = GLFW_PRESS;
    Application* app = AppOf(window);
    app->OnKey(ImGuiKey_ModCtrl, (mods & GLFW_MOD_CONTROL) != 0);
    app->OnKey(ImGuiKey_ModShift, (mods & GLFW_MOD_SHIFT) != 0);
    app->OnKey(ImGuiKey_ModAlt, (mods & GLFW_MOD_ALT) != 0);
    app->OnKey(ImGuiKey_ModSuper, (mods & GLFW_MOD_SUPER) != 0);
    app->OnKey(ToImGuiKey(key), action == GLFW_PRESS);
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
}

void OnChar(GLFWwindow* window, unsigned int codepoint)
{
    AppOf(window)->OnText(codepoint);
}

} // namespace

int main(int argc, char** argv)
{
    AppConfig config;
    config.AssetRoot        = (ExecutableDir() / "Assets").string() + "/";
    config.QueryMemoryBytes = ResidentMemoryBytes;
    config.MemoryLabel      = "Resident";

    // Usage: DiligentSceneDemo [model.gltf|.glb] [--mode vk|gl] [--frames N] [--screenshot out.png] [--orbit DX]
    //                          [shared app flags: --scene ID --set ID=V --fixed-dt S --cycle-scenes N --no-ui]
    //   --mode vk|gl        graphics backend (default: vk if built, else gl)
    //   --frames N          close the window after N frames (smoke tests / CI)
    //   --screenshot PATH   save the last frame (needs --frames) as PNG
    //   --orbit DX          orbit the camera by DX pixels before rendering
    //   model path          glTF for the helmet scene instead of DamagedHelmet
#if DEMO_HAS_VULKAN
    std::string mode = "vk";
#else
    std::string mode = "gl";
#endif
    long        maxFrames = -1;
    std::string screenshotPath;
    float       initialOrbit = 0;

    const std::vector<std::string> rest = ParseAppArgs(std::vector<std::string>(argv + 1, argv + argc), config);
    for (size_t i = 0; i < rest.size(); ++i)
    {
        const std::string& arg = rest[i];
        if (arg == "--mode" && i + 1 < rest.size())
            mode = rest[++i];
        else if (arg == "--frames" && i + 1 < rest.size())
            maxFrames = std::stol(rest[++i]);
        else if (arg == "--screenshot" && i + 1 < rest.size())
            screenshotPath = rest[++i];
        else if (arg == "--orbit" && i + 1 < rest.size())
            initialOrbit = std::stof(rest[++i]);
        else if (arg.rfind("--", 0) == 0)
        {
            std::fprintf(stderr, "Unknown or incomplete option '%s'\n", arg.c_str());
            return 1;
        }
        else
            config.ModelOverride = arg;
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

    config.UIScale = ContentScale(window);

    RendererCreateInfo rendererCI;
    rendererCI.Width              = static_cast<Diligent::Uint32>(fbWidth);
    rendererCI.Height             = static_cast<Diligent::Uint32>(fbHeight);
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
            glfwSetCharCallback(window, OnChar);

            app.OnOrbit(initialOrbit, 0);

            double prevTime   = glfwGetTime();
            long   frameCount = 0;
            while (!glfwWindowShouldClose(window) && !app.WantsQuit())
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
        glfwSetCharCallback(window, nullptr);

        app.Shutdown(); // explicit: GPU objects die while the window/GL context is still alive
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
