// Dernier recours en cas d'erreur fatale. Le détail est ajouté, avec la date et la pile d'appels, au
// journal placé à côté des réglages.
// Après un plantage, une seconde instance du logiciel affiche le message à l'utilisateur.
#pragma once

#include <QString>
#include <QStringList>

namespace journal {

/// Le logiciel fournit son identité et la fonction qui rédige le message dans sa langue.
struct Logiciel {
    QString nom;
    QString version;
    QString (*messageErreur)(const QString &cause, const QString &cheminJournal);
};

/// Au démarrage, traiter l'option --crash si le programme vient d'être relancé.
bool montre_plantage(const QStringList &arguments, const Logiciel &logiciel);

/// Pour un démarrage ordinaire, préparer le journal et les gestionnaires d'erreur.
/// Les tests désactivent la relance pour éviter l'ouverture d'une boîte de dialogue.
void installe(const QString &cheminJournal, const Logiciel &logiciel, bool relance = true);

} // namespace journal
