#pragma once

#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <print>
#include <string>

std::optional<std::string> readFileBinary(const std::filesystem::path& path);