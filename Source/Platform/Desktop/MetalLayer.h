#pragma once

// macOS-only helpers for Vulkan (MoltenVK). MoltenVK renders into a
// CAMetalLayer, so the window's content view must be backed by one before
// Diligent creates the Vulkan surface. Implemented in MetalLayer.mm.

struct GLFWwindow;

// Makes the window's content view layer-backed by a CAMetalLayer and returns
// the NSView* (as void*) to pass in Diligent::MacOSNativeWindow::pNSView.
void* AttachMetalLayer(GLFWwindow* window);

// Keeps the layer's scale in sync when the window moves between displays
// with different backing scale factors (Retina <-> non-Retina).
void UpdateMetalLayerScale(GLFWwindow* window);
