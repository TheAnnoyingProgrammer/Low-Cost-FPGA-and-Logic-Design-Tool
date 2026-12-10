#include "03_ProjectFile.h"
#include <algorithm>
#include <filesystem>
#include "01_JsonFile.h"
#include "02_LibraryFile.h"

namespace
{
std::string resolveLibraryPath(const Project& project, const std::string& libraryPath)
{
    const std::filesystem::path path(libraryPath);
    if (path.is_absolute() || project.filePath.empty()) return libraryPath;
    return (std::filesystem::path(project.filePath).parent_path() / path).string();
}

void rememberLibraryPath(Project& project, const std::string& libraryPath)
{
    auto& paths = project.libraryPaths;
    if (std::find(paths.begin(), paths.end(), libraryPath) == paths.end())
        paths.push_back(libraryPath);
}

const std::string moduleKindText = "module";
const std::string projectKindText = "project";
const std::string stateMachineKindText = "statemachine";
const std::string simulationKindText = "simulation";

DocumentKind kindFromText(const std::string& text)
{
    if (text == moduleKindText) return DocumentKind::Module;
    if (text == stateMachineKindText) return DocumentKind::StateMachine;
    if (text == simulationKindText) return DocumentKind::Simulation;
    return DocumentKind::Project;
}

std::string kindToText(DocumentKind kind)
{
    if (kind == DocumentKind::Module) return moduleKindText;
    if (kind == DocumentKind::StateMachine) return stateMachineKindText;
    if (kind == DocumentKind::Simulation) return simulationKindText;
    return projectKindText;
}

void fillPortsFromJson(Project& project, const Json& json)
{
    if (!json.contains("ports")) return;
    project.ports = fromJsonArray<Port>(json.at("ports"), portFromJson);
}

void fillModulesFromJson(Project& project, const Json& json)
{
    for (const Json& module : json.value("modules", Json::array()))
        project.storeModule(definitionFromJson(module));
}

void fillProjectFromJson(Project& project, const Json& json)
{
    project.name = json.value("name", "Untitled");
    project.kind = kindFromText(json.value("kind", projectKindText));
    if (project.isSimulation()) project.addLibrary(Library::makeSimulation());
    project.boardWidth = json.value("width", project.isModuleLike() ? BoardLayout::ModuleWidth : BoardLayout::ProjectWidth);
    fillPortsFromJson(project, json);
    project.storedHeight = json.value("height", 0.0);
    if (json.contains("machine") && json.at("machine").is_object()) project.machine = stateMachineFromJson(json.at("machine"));
    fillModulesFromJson(project, json);
    for (const std::string& libraryPath : json.value("libraries", std::vector<std::string>{}))
        importLibrary(project, libraryPath);
    project.instances = fromJsonArray<Instance>(json.value("instances", Json::array()), instanceFromJson);
    project.wires = fromJsonArray<Wire>(json.value("wires", Json::array()), wireFromJson);
    project.layoutPorts();
}

Json modulesToJson(const Project& project)
{
    Json modules = Json::array();
    for (const Definition* module : project.modules())
        modules.push_back(toJson(*module));
    return modules;
}
}

Json projectToJson(const Project& project)
{
    return { {"name", project.name},
            {"kind", kindToText(project.kind)},
            {"machine", project.isStateMachine() ? toJson(project.machine) : Json(nullptr)},
            {"width", project.boardWidth},
            {"height", project.boardHeight()},
            {"ports", toJsonArray(project.ports)},
            {"modules", modulesToJson(project)},
            {"libraries", project.libraryPaths},
            {"instances", toJsonArray(project.instances)},
            {"wires", toJsonArray(project.wires)} };
}

void resetProject(Project& project)
{
    project = Project();
}

bool saveProject(Project& project, const std::string& path)
{
    if (!writeJsonFile(path, projectToJson(project))) return false;
    project.filePath = path;
    return true;
}

bool loadProject(Project& project, const std::string& path)
{
    std::optional<Json> json = readJsonFile(path);
    if (!json) return false;

    Project loaded;
    loaded.filePath = path;
    try
    {
        fillProjectFromJson(loaded, *json);
    }
    catch (const Json::exception&)
    {
        return false;
    }

    project = std::move(loaded);
    project.resolveDefinitions();
    project.syncInstanceCounters();
    return true;
}

bool importModule(Project& project, const std::string& modulePath)
{
    Project module;
    if (!loadProject(module, modulePath) || !module.isModuleLike()) return false;
    if (project.isModuleLike() && module.name == project.name) return false;

    project.mergeModulesFrom(module);
    project.storeModule(module.toModuleDefinition());
    return true;
}

bool importLibrary(Project& project, const std::string& libraryPath)
{
    rememberLibraryPath(project, libraryPath);

    std::optional<Library> library = loadLibrary(resolveLibraryPath(project, libraryPath));
    if (!library) return false;

    project.addLibrary(*library);
    project.resolveDefinitions();
    return true;
}