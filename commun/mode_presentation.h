// Le mode présentation concerne la fenêtre entière, y compris les menus et les graphes.
#pragma once

#include <QAction>
#include <QFont>

#include <functional>
#include <optional>

class QMainWindow;

namespace mevsuite {

enum class CommandeZoom { Agrandir, Reduire, TailleNormale };

/// Une action du menu Fichier. Sa coche indique si la présentation est en cours.
class ModePresentation : public QAction {
public:
    explicit ModePresentation(QMainWindow &fenetre);
    void traduit(bool anglais);

    /// Le zoom de projection est indépendant des préférences enregistrées.
    double zoom_voulu(double zoomHabituel) const;
    double zoom_affiche(double zoomHabituel, double maximum) const;
    double prochain_zoom(CommandeZoom commande, double zoomActuel, double zoomHabituel) const;
    void regle_zoom(double zoom) { m_zoomTemporaire = zoom; }
    bool maximisee_hors_presentation() const;

    /// Les mêmes touches fonctionnent en fenêtre et en plein écran.
    /// MeVCine réutilise ces actions dans sa fenêtre de pointage.
    QList<QAction *> installe_raccourcis_zoom(std::function<void(CommandeZoom)> executer);

protected:
    bool eventFilter(QObject *objet, QEvent *evenement) override;

private:
    void bascule(bool actif);
    QMainWindow &m_fenetre;
    bool m_etaitMaximisee = false;
    std::optional<double> m_zoomTemporaire;
};

/// Partir de la police d'origine à chaque changement évite de cumuler les arrondis.
QFont police_interface(QFont police, double zoom);

} // namespace mevsuite
