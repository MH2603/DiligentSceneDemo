#pragma once

#include <memory>
#include <string>

class IDemoScene;

// One factory per scene, each defined inside its own directory
// (Source/Scenes/<Name>/). RegisterScenes.cpp wires them to SceneInfo entries.
// A scene's implementation can change freely without touching shared files.

std::unique_ptr<IDemoScene> CreateHelmetScene(std::string modelPath); // empty = DamagedHelmet
std::unique_ptr<IDemoScene> CreateEmptyScene();
std::unique_ptr<IDemoScene> CreateFailingScene();
std::unique_ptr<IDemoScene> CreateAnimationScene();
std::unique_ptr<IDemoScene> CreateGrassScene();
std::unique_ptr<IDemoScene> CreateWaterScene();
std::unique_ptr<IDemoScene> CreateSnowScene();
std::unique_ptr<IDemoScene> CreateFlowFieldScene();
