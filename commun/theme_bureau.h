#pragma once

#include <Qt>

namespace mevsuite {

/// Choisir clair, sombre ou automatique (Qt::ColorScheme::Unknown).
/// Installer d'abord le style des boutons et des menus du logiciel.
void choisit_theme(Qt::ColorScheme choix);

/// Le choix de l'utilisateur reste « automatique » même si le bureau change de thème.
Qt::ColorScheme theme_choisi();

} // namespace mevsuite
