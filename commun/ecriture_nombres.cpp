#include "ecriture_nombres.h"

#include <QLocale>

#include <algorithm>
#include <charconv>
#include <iterator>

namespace {

// Les nombres les plus proches de zéro peuvent demander plus de 300 décimales.
// La place est réservée sur la pile, sans allocation pour chaque valeur du CSV.
constexpr int TAILLE_NOMBRE = 1100;

void ajoute_nombre(QString &texte, double valeur, std::chars_format format, int precision, QChar separateur)
{
    char nombre[TAILLE_NOMBRE];
    const auto [fin, erreur] = std::to_chars(nombre, std::end(nombre), valeur, format, precision);
    if (erreur != std::errc()) {
        // Cas d'une précision qui dépasse la place prévue.
        const char notation = format == std::chars_format::fixed ? 'f' : 'g';
        texte += QString::number(valeur, notation, precision).replace(u'.', separateur);
        return;
    }
    if (separateur == u',')
        std::replace(nombre, fin, '.', ',');
    texte += QLatin1StringView(nombre, fin - nombre);
}

} // namespace

void ajoute_decimal(QString &texte, double valeur, int decimales, QChar separateur)
{
    ajoute_nombre(texte, valeur, std::chars_format::fixed, decimales, separateur);
}

void ajoute_significatif(QString &texte, double valeur, int chiffres)
{
    ajoute_nombre(texte, valeur, std::chars_format::general, std::max(chiffres, 1), u'.');
}

QString virgule_fixe(double valeur, int decimales)
{
    QString texte;
    ajoute_decimal(texte, valeur, decimales, u'.');
    return texte;
}

QString plus_court(double valeur)
{
    char nombre[TAILLE_NOMBRE];
    const auto [fin, erreur] = std::to_chars(nombre, std::end(nombre), valeur, std::chars_format::fixed);
    if (erreur != std::errc())
        return QString::number(valeur, 'f', QLocale::FloatingPointShortest);
    return QString::fromLatin1(nombre, fin - nombre);
}
