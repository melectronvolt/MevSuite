#pragma once

#include <QByteArray>
#include <QIODevice>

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
