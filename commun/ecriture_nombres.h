// Écrire les nombres de la séance et les colonnes d'un export CSV.
#pragma once

#include <QString>

/// Arrondir à un nombre de décimales fixé. Exemple avec deux décimales, 1.5 donne 1.50.
QString virgule_fixe(double valeur, int decimales);

/// Écriture sans exposant la plus courte qui restitue exactement la valeur à la relecture.
QString plus_court(double valeur);

/// Ajouter directement un nombre au texte en cours pour éviter de créer une
/// chaîne par case. Le séparateur décimal est le point ou la virgule.
void ajoute_decimal(QString &texte, double valeur, int decimales, QChar separateur);

/// Avec trois chiffres significatifs, 12.34 donne 12.3 et 0.1234 donne 0.123.
void ajoute_significatif(QString &texte, double valeur, int chiffres);
