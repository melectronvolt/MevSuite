// Le mode Simplifié guide la prise de mesures en six étapes.
//
// 1. la vidéo : on la regarde en entier, puis on peut garder le début et la fin du mouvement et
//    tracer un cadre autour de la zone utile (facultatif) ;
// 2. l'origine du repère, choisie d'un clic ;
// 3. l'orientation des axes, choisie parmi quatre repères dessinés ;
// 4. l'échelle : on sélectionne l'étalon sur l'image, puis on donne sa longueur réelle (en mm, cm
//    ou m) ;
// 5. le pointage, image par image, avec les mesures (t, x, y) à vérifier ou corriger à droite ;
// 6. l'export : copie pour Python ou fichier CSV.
//
// Les étapes 1 à 4 restent modifiables après le pointage : les positions sont gardées en pixels de
// la vidéo, et les mesures sont recalculées. Aux étapes 2 et 3, l'origine se déplace aussi en la
// faisant glisser.

#pragma once

#include <QAbstractButton>
#include <QString>
#include <QWidget>

#include <array>
#include <optional>

class App;
class ControlesImage;
class QCheckBox;
class QComboBox;
class PanneauDecoupage;
class PanneauLoupe;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QToolButton;
class TableauMesures;
class ZoneVideo;

enum class Etape { Video, Origine, Axes, Echelle, Pointage, Export };

inline constexpr std::array TOUTES_LES_ETAPES = {Etape::Video,   Etape::Origine,  Etape::Axes,
                                                 Etape::Echelle, Etape::Pointage, Etape::Export};

/// numéro d'une étape, à partir de 1
inline int numero(Etape e)
{
    return static_cast<int>(e) + 1;
}
/// nom d'une étape, dans la langue de l'interface
QString nom(Etape e);
std::optional<Etape> suivante(Etape e);
std::optional<Etape> precedente(Etape e);

/// les quatre orientations possibles des axes : sens de x, sens de y
inline constexpr std::array<std::pair<int, int>, 4> ORIENTATIONS = {{{1, 1}, {-1, 1}, {1, -1}, {-1, -1}}};

/// le sens des axes, en mots : « x vers la droite », « y vers le haut »
std::pair<QString, QString> sens_en_mots(int sens_x, int sens_y);

struct Guide {
    Etape etape = Etape::Video;
    /// Conserve l’étape du guide lors d’un aller-retour par le mode Expert.
    bool deja_utilise = false;
    /// l'élève a placé l'origine
    bool origine_choisie = false;
    /// l'élève a choisi l'orientation des axes (aucune n'est proposée d'office)
    bool axes_choisis = false;
    /// la longueur de l'étalon, telle qu'elle est saisie
    QString saisie_etalon;
    std::optional<QString> erreur_etalon;
    /// donner le focus au champ de la longueur (l'étalon vient d'être tracé)
    bool focus_saisie = false;

    /// on ne pointe qu'à l'étape du pointage, ou pour refaire une mesure depuis le tableau
    bool pointage_permis(bool refait) const
    {
        return etape == Etape::Pointage || (refait && etape >= Etape::Pointage);
    }

    /// Revenir à la première étape qu'il reste à faire avant de pointer.
    void reprend(bool echelle_definie, bool origine = true, bool axes = true)
    {
        origine_choisie = origine;
        axes_choisis = axes;
        if (!origine_choisie)
            etape = Etape::Origine;
        else if (!axes_choisis)
            etape = Etape::Axes;
        else
            etape = echelle_definie ? Etape::Pointage : Etape::Echelle;
    }
};

/// Bouton de choix d'une orientation des axes : un petit repère dessiné et sa description, sur deux
/// lignes. Son nom accessible est la description (« x vers la droite, y vers le haut »).
class BoutonAxes : public QAbstractButton {
    Q_OBJECT

public:
    BoutonAxes(int sens_x, int sens_y, QWidget *parent);
    QSize sizeHint() const override;
    int sens_x() const { return m_sx; }
    int sens_y() const { return m_sy; }
    /// la description, dans la langue de l'interface
    QString description() const;

protected:
    void paintEvent(QPaintEvent *) override;
    void changeEvent(QEvent *event) override;

private:
    int m_sx, m_sy;
};

/// L'interface du mode Simplifié : le bandeau des étapes ; à gauche, la loupe et les coordonnées du
/// point visé, les consignes de l'étape en cours et les boutons Précédent et Suivant ; l'image de la
/// vidéo ; le tableau des mesures (à droite, à partir du pointage)
class PageGuide : public QWidget {
    Q_OBJECT

public:
    PageGuide(App &app, QWidget *parent);
    void actualise();
    /// après un mouvement de la souris sur l'image
    void maj_souris();
    ZoneVideo *zone() const { return m_zone; }
    TableauMesures *tableau() const { return m_tableau; }
    QLineEdit *saisie_etalon() const { return m_saisie; }
    QComboBox *unite_etalon() const { return m_e_unite; }

private:
    bool eventFilter(QObject *objet, QEvent *event) override;
    void ajuste_largeur_tableau();
    QWidget *etape_video();
    QWidget *etape_origine();
    QWidget *etape_axes();
    QWidget *etape_echelle();
    QWidget *etape_pointage();
    QWidget *etape_export();

    App &m_app;
    std::array<QPushButton *, TOUTES_LES_ETAPES.size()> m_etapes{};
    QWidget *m_refait;
    QLabel *m_refait_texte;
    QPushButton *m_refait_annuler;
    QStackedWidget *m_pages;
    QPushButton *m_precedent, *m_suivant;
    PanneauLoupe *m_loupe;
    /// le filet sous la loupe (caché avec elle à l'étape Vidéo)
    QWidget *m_trait_loupe;
    ZoneVideo *m_zone;
    ControlesImage *m_controles_image;
    QSplitter *m_separation;
    QWidget *m_droite;
    QLabel *m_titre_tableau;
    TableauMesures *m_tableau;

    // 1. vidéo
    QLabel *m_v_titre, *m_v_couchee;
    QWidget *m_v_rotation;
    QPushButton *m_v_gauche, *m_v_droite;
    PanneauDecoupage *m_v_decoupage;
    // 2. origine
    QLabel *m_o_titre, *m_o_consigne, *m_o_reussite, *m_o_remarque;
    // 3. axes
    QLabel *m_a_titre, *m_a_consigne, *m_a_reussite, *m_a_remarque;
    std::array<BoutonAxes *, 4> m_a_boutons{};
    // 4. échelle
    QLabel *m_e_titre, *m_e_consigne_a, *m_e_attention, *m_e_consigne_b, *m_e_remarque, *m_e_erreur, *m_e_etat;
    QPushButton *m_e_annuler, *m_e_selection, *m_e_valider;
    QWidget *m_e_ligne;
    QLineEdit *m_saisie;
    QComboBox *m_e_unite;
    // 5. pointage
    QLabel *m_p_titre, *m_p_consigne1, *m_p_consigne2, *m_p_remarque, *m_p_nombre, *m_p_derniere, *m_p_ralenti_texte,
        *m_p_ips, *m_p_cadence;
    QPushButton *m_p_annuler;
    QToolButton *m_p_ralenti;
    QCheckBox *m_p_visee;
    QWidget *m_p_ralenti_contenu;
    QLineEdit *m_p_saisie_ips;
    // 6. export
    QLabel *m_x_titre, *m_x_consigne1, *m_x_reussite, *m_x_consigne2, *m_x_apercu;
    QPushButton *m_x_copier, *m_x_csv, *m_x_projet;
    QPlainTextEdit *m_x_texte;
};
