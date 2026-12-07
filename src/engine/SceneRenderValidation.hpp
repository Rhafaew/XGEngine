#pragma once
namespace engine {
struct ProjectDocument;
// Requires the caller's current graphics context; also checks destination
// geometry/bounds/textures before an editor export creates its staging folder.
void validateProjectRendering(const ProjectDocument &project);
} // namespace engine
