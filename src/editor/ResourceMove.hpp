#pragma once
#include "editor/ResourceRepair.hpp"
namespace editor {
struct ResourceMoveUse {
    std::filesystem::path document, base;
    FileRevision revision;
    std::map<std::string,std::string> fields;
    // Instance revision fields that follow a previously up-to-date prefab.
    std::map<std::string,std::filesystem::path> prefabRevisions;
    bool prefab=false;
};
struct ResourceMove {
    std::filesystem::path project, source;
    std::string hash;
    std::map<std::filesystem::path, ResourceMoveUse> uses;
    bool libraryModel=false;
};
ResourceMove previewResourceMove(const std::filesystem::path &project,const std::filesystem::path &source);
void recoverResourceMove(const std::filesystem::path &manifest);
void moveProjectResource(const ResourceMove &preview,const std::filesystem::path &relativeDestination);
}
