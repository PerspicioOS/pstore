// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <string>

// Categorias da loja, a partir das categorias principais do freedesktop.org.
// A ordem dos bits é a mesma da lista em src/app/catalog.cpp.
inline unsigned categoryBit(const std::string &c)
{
    if (c == "AudioVideo" || c == "Audio" || c == "Video") return 1u << 0;
    if (c == "Graphics" || c == "Photography") return 1u << 1;
    if (c == "Network") return 1u << 2;
    if (c == "Office") return 1u << 3;
    if (c == "Game") return 1u << 4;
    if (c == "Education") return 1u << 5;
    if (c == "Science") return 1u << 6;
    if (c == "Development") return 1u << 7;
    if (c == "Utility") return 1u << 8;
    if (c == "System" || c == "Settings") return 1u << 9;
    return 0;
}
