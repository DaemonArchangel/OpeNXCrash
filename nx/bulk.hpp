#pragma once

#include "cook/cook_plan.hpp"
#include "cook/pack.hpp"
#include "inspect.hpp"

bool texture_layout(const PackEntry& entry);
std::string inspect_payloads(const Pack& pack, FILE* detail);
std::string inspect_secondary(const std::string& directory, const CookPlan& plan,
                              FILE* detail, PackProgress progress);
