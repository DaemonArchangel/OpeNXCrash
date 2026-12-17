#pragma once

#include <cstdio>
#include <string>

using PackProgress = bool (*)(unsigned done, unsigned total);
std::string inspect_core(const char* path, FILE* detail, PackProgress progress);
