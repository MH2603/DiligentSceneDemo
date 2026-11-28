Mục tiêu là tạo một ứng dụng có thể render một scene 3D đơn giản, ví dụ một ngôi nhà, một căn phòng hoặc một model 3D, sau đó build và chạy trên nhiều nền tảng:

* macOS  
* Windows  
* Android  
* Web Browser

Đây là một scope rất hợp lý để bắt đầu học Graphics Programming, C++ và sử dụng Claude Code.

## **1\. Kiến trúc mình đề xuất**

**Rendering Demo Application**

Scene · Camera · Input · Application Lifecycle

**Rendering Abstraction**

Mesh · Material · Texture · Shader · Lighting

**Diligent Engine**

Device · Context · Swap Chain · GPU Resources

**Desktop**

macOS / Windows

Metal / D3D / Vulkan

**Mobile**

Android

Vulkan / OpenGL ES

**Web**

Browser

WebGL / WebGPU\*

\*Backend và khả năng hỗ trợ thực tế cần xác minh theo phiên bản Diligent Engine.

Một nguyên tắc quan trọng: rendering code nên độc lập với platform. Chỉ phần tạo window, input, surface và lifecycle mới cần platform-specific implementation.

## **2\. Diligent Engine có hỗ trợ đúng các platform bạn muốn không?**

Tin tốt là **có**. README hiện tại của repository chính thức đã liệt kê hỗ trợ WebGL và WebGPU, bên cạnh Android, macOS và Windows.

GitHub+1

Đây là ma trận backend đáng chú ý:

| Platform | Graphics API |
| ----- | ----- |
| macOS | OpenGL, Vulkan, Metal\* |
| Windows | Direct3D 11/12, Vulkan, OpenGL |
| Android | OpenGL ES, Vulkan |
| Web | WebGL 2, WebGPU |

\*Metal backend yêu cầu commercial license theo README hiện tại. Vulkan trên macOS cần portability layer như MoltenVK.

GitHub+1

Điều này có nghĩa bạn không cần tự viết một rendering backend riêng cho từng platform.

Ví dụ:

* macOS: dùng Vulkan hoặc OpenGL để bắt đầu.  
* Android: dùng Vulkan hoặc OpenGL ES.  
* Web: dùng WebGL hoặc WebGPU.

Một lưu ý: đây là các target build riêng biệt. Bạn sẽ compile C++ thành native binary cho macOS/Android, còn Web sẽ compile thành WebAssembly thông qua Emscripten.

## **3\. Thiết kế project tối giản**

Mình đề xuất cấu trúc khác với Game Engine thông thường:

```
DiligentSceneDemo/
│
├── CMakeLists.txt
├── CMakePresets.json
├── CLAUDE.md
│
├── External/
│   └── DiligentEngine/
│
├── Source/
│   │
│   ├── Core/
│   │   ├── Application.h
│   │   ├── Application.cpp
│   │   ├── Camera.h
│   │   └── Camera.cpp
│   │
│   ├── Rendering/
│   │   ├── Renderer.h
│   │   ├── Renderer.cpp
│   │   ├── ModelRenderer.h
│   │   ├── ModelRenderer.cpp
│   │   ├── Material.h
│   │   └── Material.cpp
│   │
│   ├── Scene/
│   │   ├── Scene.h
│   │   ├── Scene.cpp
│   │   └── SceneObject.h
│   │
│   └── Platform/
│       ├── Desktop/
│       ├── Android/
│       └── Web/
│
├── Assets/
│   ├── Models/
│   │   └── House/
│   │       ├── house.gltf
│   │       └── textures/
│   │
│   └── Shaders/
│       ├── Basic.vsh
│       └── Basic.psh
│
└── Build/
    ├── MacOS/
    ├── Android/
    └── Web/
```

Không cần ECS, Physics, Audio, Inventory, Animation System hay UI Framework ở giai đoạn này.

### **Các module thực sự cần thiết**

| Module | Trách nhiệm |
| ----- | ----- |
| Application | Khởi tạo và quản lý vòng đời ứng dụng |
| Renderer | Khởi tạo Diligent và render frame |
| Camera | View/Projection, camera movement |
| Scene | Quản lý các đối tượng cần render |
| ModelRenderer | Render mesh và material |
| Asset Loader | Load model và texture |
| Platform | Window, surface, input, lifecycle |

Đặc biệt, hãy giữ `Renderer` độc lập với `Platform`.

Ví dụ, `Renderer` không nên biết Android đang sử dụng `ANativeWindow` hay Web đang sử dụng HTML Canvas. Platform layer sẽ chịu trách nhiệm cung cấp native handles hoặc surface tương ứng cho Diligent.

## **4\. Chọn định dạng model: glTF 2.0**

[Home Studio 3D model \| CGTrader](https://images.openai.com/static-rsc-4/q7FfjV2UeBCGP8dJHzKNw48JbNAHH6YIc1xlP5m6NbgA7oaD0lHY8-OilnfdD_njQs5nO5STwZpmYHFaDBkR2a_bj4bHTqaM1fK8Tp28-VN9df_SToWjfpklZqSuNd0OixQygpwYcwA95riZJ90akxXKqEEk9PCDJUHuhOzwmS0?purpose=inline)  
[Classic Style Porch House Without Furniture Low-poly 3D Model (.glTF \+ Textures) 2025 \- Free Daz 3D Models](https://images.openai.com/static-rsc-4/9yrzp-Kh0L5YfgfKv1Ie4BeYvbjPO1GJGEuT3T7hGV_UMWqmT6qmzgwwfllWtRUB9f162kUsPzhzFAEwhzLRlSYHwfNSUJ-9D35Xcrawqr6ADu4fAJn9bWyF5DJ1PK8BaE9PTv_a3FL0WJTKJiwSg-9MQ9lzCHsxJN67LvLOB-c?purpose=inline)  
[Mediterranean Double House 52 \- Download Free 3D model by Trident Modular (@tridentmh) \[c732eab\] \- Sketchfab](https://images.openai.com/static-rsc-4/OF9rcRQ9p63pxeR-Vv6uHfXyafdtaer9k33DPwJmTNSH49WA0KekFiqEFZnKzFVL_pz_rSeFK1OE_OZ-EPzjOIf2z6AS3076dcC0lkV6I3yudKjpWbfP7fhUpB7FAt0BBINDk-Ip96_VKQeRJbSRICpI5tEUptEwyAeuHG_Hgig?purpose=inline)  
11

Mình khuyên sử dụng **glTF 2.0** làm định dạng asset chính.

Lý do:

* Phổ biến trong Web 3D.  
* Hỗ trợ mesh, material, texture.  
* Hỗ trợ PBR Metallic-Roughness.  
* Có thể export từ Blender.  
* Diligent Engine đã có glTF loader và PBR renderer trong hệ sinh thái của mình.  
   Diligent Graphics+1

Điều này giúp bạn không phải tự viết model importer ngay từ đầu.

Về rendering, mình đề xuất bắt đầu với:

1. Static Mesh.  
2. Texture Sampling.  
3. PBR Material.  
4. Directional Light.  
5. Ambient Lighting.  
6. Camera Orbit.  
7. Shadow Mapping (sau).

Kết quả đầu tiên chỉ cần một ngôi nhà có texture, ánh sáng và camera xoay quanh model.

## **5\. Build strategy: nên làm platform nào trước?**

Mình khuyên không phát triển đồng thời cả ba platform.

1. **macOS – Development platform**  
   Bắt đầu tại đây  
   * Build C++ bằng Clang.  
   * CMake \+ Xcode.  
   * Khởi tạo Diligent.  
   * Render model glTF.  
   * Implement camera và lighting.  
2. Đây là môi trường thuận tiện nhất để Claude Agent build, debug và sửa code liên tục.  
3. **Web – Emscripten**  
   * Compile C++ thành WebAssembly.  
   * Render vào HTML Canvas.  
   * Thử WebGL trước.  
   * Sau đó thử WebGPU.  
4. Diligent hiện có hướng dẫn build WebGL/WebGPU với Emscripten trong repository.  
    GitHub  
5. **Android – Android NDK**  
   * Build C++ native library.  
   * Tích hợp Android Activity.  
   * Khởi tạo Vulkan hoặc OpenGL ES.  
   * Xử lý application lifecycle và surface recreation.  
6. Diligent có sẵn Android samples để tham khảo.  
    diligentgraphics.github.io+1

## **6\. Một số repository và tài liệu nên tham khảo**

**Diligent Engine**

[GitHub Repository](https://github.com/DiligentGraphics/DiligentEngine?utm_source=chatgpt.com)

Source chính và các submodules.

[Vulkan glTF 2.0 C++ physical based rendering \-](https://images.openai.com/static-rsc-4/uTrDjpfjSGACu8ua2wZJd888xZKNJ-2o44aNSDdRmZLptiQ9ZxvtyS1bPRkc_j-xUg2P_KNYVUHrzUmiPNq8RGH5wenjqvIYrpks9DJBzXuxN8StVZVllfj1F_uuR9hGZcR3zqKPJCAKjxabUD7v_xYbo0JQGO1qlZfWQ49ALAY?purpose=inline)

**Diligent GLTF Viewer**

[DiligentSamples](https://github.com/DiligentGraphics/DiligentSamples?utm_source=chatgpt.com)

Đây là sample mình đặc biệt khuyên bạn đọc. Nó gần với sản phẩm bạn muốn làm nhất.

[EmscriptenでC言語実装のHelloWorldを動かしてみた \| DevelopersIO](https://images.openai.com/static-rsc-4/GIrI8hTHa4hYBOpwS24tSCEM0EmMRUpKBTyJ6BwKJ0ZAfDoOiT9FTAGV9FzqPviUSWhbmkZOBYySz12WaOsP-L7A25YRsQTIbqnvOa5_wJIMMekbQst6X8khc6Z4HhE4UkrV7BQZFYUgrkIxw5Gaun47ETabVEPzoxb7hF1Zi9c?purpose=inline)

**Emscripten**

[Documentation](https://emscripten.org/docs/index.html?utm_source=chatgpt.com)

C++ → WebAssembly.

[Khronos glTF Viewer by The Khronos Group, Inc.](https://images.openai.com/static-rsc-4/IBZojYSRbGR6RBszeU_4hcwKbqGNbgt4HgYCBWMtVN7GNG9eZsLhMXNpIWt8ECsKJjqRgU48GPWoRC6gY0KAkVcBlbzMjF898xR6zVJ3EW9VMy_XD8Mbn5SZsEMoDC4NA0mK-TCUjWMXGwMd_Xs5vTga-KOUiTCFzU3z2xX365k?purpose=inline)

**glTF 2.0**

[Official Specification](https://registry.khronos.org/glTF/?utm_source=chatgpt.com)

Chuẩn model và material cho scene.

