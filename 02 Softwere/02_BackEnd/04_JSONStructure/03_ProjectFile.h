#pragma once

#include <string>
#include "00_JsonConvert.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

Json projectToJson(const Project& project);
void resetProject(Project& project);
bool saveProject(Project& project, const std::string& path);
bool loadProject(Project& project, const std::string& path);
bool importModule(Project& project, const std::string& modulePath);
bool importLibrary(Project& project, const std::string& libraryPath);