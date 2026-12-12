#pragma once

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>

/// Après un déplacement, l'original et la nouvelle copie peuvent tous deux être absents.
/// QFileInfo peut alors les juger égaux, car leurs deux chemins canoniques sont vides.
inline bool meme_fichier(const QString &original, const QString &destination)
{
    if (original.isEmpty() || destination.isEmpty())
        return false;
    const QFileInfo source(original), cible(destination);
    if (source.exists() && cible.exists())
        return source == cible; // tient aussi compte des liens symboliques

    const QString a = QDir::cleanPath(source.absoluteFilePath());
    const QString b = QDir::cleanPath(cible.absoluteFilePath());
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}

/// Une écriture peut ne traiter qu'une partie des données, par exemple si le
/// disque se remplit. Avant de valider un QSaveFile, vérifier que tout est écrit.
inline bool ecrit_tout(QIODevice &destination, const QByteArray &donnees)
{
    qint64 position = 0;
    while (position < donnees.size()) {
        const qint64 restants = donnees.size() - position;
        const qint64 ecrits = destination.write(donnees.constData() + position, restants);
        if (ecrits <= 0)
            return false;
        position += ecrits;
    }
    return true;
}
