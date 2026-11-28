#include "Platform/Desktop/MetalLayer.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

void* AttachMetalLayer(GLFWwindow* window)
{
    NSWindow* nsWindow = glfwGetCocoaWindow(window);
    NSView*   view     = [nsWindow contentView];

    CAMetalLayer* layer = [CAMetalLayer layer];
    // Render at full pixel resolution (matches glfwGetFramebufferSize).
    layer.contentsScale = nsWindow.backingScaleFactor;

    // Layer-hosting view: assign the layer first, then enable it.
    [view setLayer:layer];
    [view setWantsLayer:YES];

    return (void*)view;
}

void UpdateMetalLayerScale(GLFWwindow* window)
{
    NSWindow* nsWindow = glfwGetCocoaWindow(window);
    CALayer*  layer    = [[nsWindow contentView] layer];
    if ([layer isKindOfClass:[CAMetalLayer class]])
        layer.contentsScale = nsWindow.backingScaleFactor;
}
