#include "engine_next/project/ProjectStore.hpp"

#include <SDL3/SDL.h>

#include <charconv>
#include <iostream>
#include <string_view>

int runEditor(int smokeFrames);

int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "--new-project") {
        auto result = nova::project::createEmptyProject(argv[2], "Novo Projeto");
        if (!result) { std::cerr << result.error << '\n'; return 2; }
        std::cout << "Projeto vazio criado: " << result.project->root.string() << '\n';
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--check-project") {
        auto result = nova::project::openProject(argv[2]);
        if (!result) { std::cerr << result.error << '\n'; return 2; }
        std::cout << "Projeto aberto: " << result.project->name << " (" << result.project->entityCount << " entidades)\n";
        return 0;
    }
    int smokeFrames = 0;
    if (argc == 3 && std::string_view(argv[1]) == "--smoke-frames") {
        const std::string_view text(argv[2]);
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), smokeFrames);
        if (error != std::errc{} || end != text.data() + text.size() || smokeFrames < 1) return 2;
    }
    return runEditor(smokeFrames);
}
