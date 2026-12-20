// Le découpage de la vidéo : l'intervalle d'images où le mouvement a lieu, et le cadre de la zone
// utile de l'image. L'élève regarde d'abord toute la vidéo (bouton Lecture sous l'image), puis
// choisit le début, la fin et le cadre ; la vue découpée s'affiche ensuite, agrandie. Le panneau des
// réglages sert à l'étape Vidéo du mode Simplifié et au bouton « Découper la vidéo » du mode Expert.

#pragma once

#include <QWidget>

class App;
class QLabel;
class QPushButton;

/// les réglages du découpage, les uns sous les autres
class PanneauDecoupage : public QWidget {
    Q_OBJECT

public:
    PanneauDecoupage(App &app, QWidget *parent);
    void actualise();

private:
    App &m_app;
    QLabel *m_regarder, *m_t_duree, *m_duree, *m_t_cadre, *m_consigne_cadre, *m_cadre, *m_remarque;
    QPushButton *m_debut, *m_fin, *m_toute, *m_effacer;
};
