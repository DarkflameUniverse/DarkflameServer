// Usage: LxfmlSplitTool <input.lxfml> [outputDir]
// Splits an unsplit LXFML model and writes each resulting model to <outputDir>/<inputStem>_<index>.lxfml

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "Game.h"
#include "Lxfml.h"

class Logger;
namespace Game {
	Logger* logger = nullptr;
}

int main(int argc, char** argv) {
	if (argc < 2) {
		std::cerr << "Usage: " << argv[0] << " <input.lxfml> [outputDir]\n";
		return 1;
	}

	const std::filesystem::path inputPath = argv[1];
	std::ifstream in(inputPath, std::ios::in | std::ios::binary);
	if (!in) {
		std::cerr << "Failed to open " << inputPath << '\n';
		return 1;
	}

	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string data = buffer.str();

	const std::filesystem::path outputDir = argc >= 3 ? std::filesystem::path(argv[2]) : inputPath.parent_path();
	if (!outputDir.empty()) std::filesystem::create_directories(outputDir);

	const auto results = Lxfml::Split(data);
	std::cout << "Split " << inputPath << " into " << results.size() << " model(s)\n";

	const auto stem = inputPath.stem().string();
	for (size_t i = 0; i < results.size(); i++) {
		const auto& result = results[i];
		const auto outPath = outputDir / (stem + "_" + std::to_string(i) + ".lxfml");
		std::ofstream out(outPath, std::ios::out | std::ios::binary);
		if (!out) {
			std::cerr << "Failed to write " << outPath << '\n';
			return 1;
		}
		out << result.lxfml;
		std::cout << "  [" << i << "] center (" << result.center.x << ", " << result.center.y << ", " << result.center.z << ") -> " << outPath << '\n';
	}

	return 0;
}
