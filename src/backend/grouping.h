// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "offer.h"

// Junta as ofertas do mesmo aplicativo (DEB, Flatpak) num só resultado.
//
// Só há três provas aceitas, nesta ordem:
//   1. o mesmo identificador AppStream (sem ".desktop" e sem diferença de maiúsculas), ou um
//      identificador que o próprio aplicativo declara em <provides>;
//   2. uma equivalência conhecida entre pacote Debian e Flatpak (tabela em grouping.cpp),
//      para pacotes que ainda usam identificadores antigos no Debian;
//   3. o mesmo nome E a mesma página oficial, sem nenhum outro candidato.
// Nomes parecidos, sozinhos, nunca agrupam.
std::vector<App> groupOffers(std::vector<Offer> offers);

std::string normalizeId(std::string id);
std::string normalizeName(const std::string &name);
std::string normalizeHomepage(std::string url);
