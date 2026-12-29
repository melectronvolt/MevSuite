// Le découpage de la vidéo et sa lecture. Le cadre est gardé en pixels de l'image : la vue découpée
// n'est qu'un agrandissement, et les mesures n'en dépendent pas.
#include "decoupage.h"

#include "app.h"
#include "cadre_image.h"
#include "dessin.h"
#include "format.h"
#include "i18n.h"
#include "icones.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>

using namespace Qt::StringLiterals;

// ------------------------------------------------------------------------------------------------
// App : le découpage
// ------------------------------------------------------------------------------------------------

bool App::decoupage_en_cours() const
{
    if (!video || refait || choix_origine || !(etat == Etat::Preparation || etat == Etat::Pointage))
        return false;
    if (simplifie())
        return guide.etape == Etape::Video;
    return m_edition_decoupage && (etat == Etat::Preparation || pointage_arrete);
}

void App::bascule_decoupage()
{
    if (m_edition_decoupage) {
        termine_decoupage();
        revient_au_debut_choisi();
    } else if (video && (etat == Etat::Preparation || (etat == Etat::Pointage && pointage_arrete)) && !refait) {
        choix_origine = false;
        m_edition_decoupage = true;
    }
}

void App::termine_decoupage()
{
    m_edition_decoupage = false;
    m_prise = 0;
    va_a_image(index);
    verifie_points_decoupes();
}

void App::revient_au_debut_choisi()
{
    if (duree_decoupee() && !pointage.image_initiale())
        va_a_image(debut_decoupe());
}

std::vector<Pointage::Cellule> App::points_hors_decoupage() const
{
    std::vector<Pointage::Cellule> points;
    // Un mobile perdu ou absent n'a pas de position, mais sa ligne compte aussi dans l'intervalle pointé.
    for (int i = 0; i < pointage.nombre_images(); ++i) {
        if (i + 1 >= debut_decoupe() && i + 1 <= fin_decoupe())
            continue;
        for (int objet = 1; objet <= pointage.nombre_objets(); ++objet) {
            if (pointage.point_de_l_objet(objet, i) || Pointage::absence_signalee(pointage.saisie(objet, i)))
                points.emplace_back(i, objet);
        }
    }
    return points;
}

void App::verifie_points_decoupes()
{
    if (decoupage_en_cours())
        return;
    const auto points = points_hors_decoupage();
    if (points.empty()) {
        m_intervalle_valide = {decoupage.debut, decoupage.fin};
        return;
    }
    std::set<int> images;
    for (const auto &[image, objet] : points)
        images.insert(image);
    Dialogue d{Dialogue::Type::Confirmation};
    d.apres = Apres{Apres::Type::EffacerHorsDecoupage};
    d.titre = trad("Garder les points hors du nouvel intervalle ?");
    d.texte = trad("Vous avez choisi les images {} à {}. Nombre d'images déjà pointées en dehors : {}.",
                   debut_decoupe(), fin_decoupe(), static_cast<int>(images.size()))
        + u"\n\n"_s
        + trad("Si vous gardez ces points, l'intervalle précédent est rétabli. Si vous les effacez, Ctrl+Z permet de les retrouver.");
    d.bouton = trad("Effacer ces points");
    d.refus = trad("Garder ces points");
    dialogues.push_back(d);
    QTimer::singleShot(0, this, &App::affiche_dialogues);
}

void App::efface_points_hors_decoupage()
{
    pointage.supprime_points(points_hors_decoupage());
    m_intervalle_valide = {decoupage.debut, decoupage.fin};
    objet_courant = 1;
    if (etat == Etat::SerieEnCours)
        passe_a_etat(Etat::Pointage);
    revient_au_debut_choisi();
    affiche_statut(trad("Points effacés. Ctrl+Z permet de les retrouver."), icones::Statut::Reussite);
}

void App::retablit_intervalle()
{
    std::tie(decoupage.debut, decoupage.fin) = m_intervalle_valide;
    elargit_decoupage_aux_points();
    va_a_image(index);
    affiche_statut(trad("Points gardés, images {} à {}", debut_decoupe(), fin_decoupe()), icones::Statut::Reussite);
}

void App::elargit_decoupage_aux_points()
{
    const auto premiere = pointage.image_initiale(), derniere = pointage.image_finale();
    if (premiere && derniere) {
        const int fin = fin_decoupe();
        decoupage.debut = std::min(debut_decoupe(), *premiere);
        if (*derniere > fin)
            decoupage.fin = *derniere;
    }
    m_intervalle_valide = {decoupage.debut, decoupage.fin};
}

std::optional<QRectF> App::region_affichee() const
{
    if (!video || !decoupage.cadre || decoupage_en_cours())
        return std::nullopt;
    const QRectF r = decoupage.cadre->intersected(QRectF(QPointF(0, 0), QSizeF(dimensions())));
    if (r.width() < 2.0 || r.height() < 2.0)
        return std::nullopt;
    return r;
}

int App::debut_decoupe() const
{
    return std::clamp(decoupage.debut, 1, std::max(nombre_images_video, 1));
}

int App::fin_decoupe() const
{
    const int n = std::max(nombre_images_video, 1);
    return decoupage.fin > 0 ? std::clamp(decoupage.fin, debut_decoupe(), n) : n;
}

int App::premiere_image() const
{
    return decoupage_en_cours() ? 1 : debut_decoupe();
}

int App::derniere_image() const
{
    return decoupage_en_cours() ? std::max(nombre_images_video, 1) : fin_decoupe();
}

bool App::duree_decoupee() const
{
    return debut_decoupe() > 1 || fin_decoupe() < nombre_images_video;
}

void App::fixe_debut()
{
    decoupage.debut = index;
    if (decoupage.fin > 0 && decoupage.fin < index)
        decoupage.fin = 0;
}

void App::fixe_fin()
{
    decoupage.fin = index;
    if (decoupage.debut > index)
        decoupage.debut = 1;
}

void App::toute_la_duree()
{
    decoupage.debut = 1;
    decoupage.fin = 0;
}

void App::efface_cadre()
{
    decoupage.cadre.reset();
}

void App::va_a_image(int i)
{
    const int avant = index;
    change_image(std::clamp(i, premiere_image(), derniere_image()));
    if (index != avant)
        prepare_objet_de_l_image();
}

Qt::CursorShape App::curseur_decoupage(Vecteur p, double echelle) const
{
    if (m_prise)
        return cadre_image::curseur(m_prise);
    const double tolerance = cadre_image::PRISE_BORD / echelle;
    return cadre_image::curseur(decoupage.cadre ? cadre_image::prise_sous(*decoupage.cadre, {p.x, p.y}, tolerance) : 0);
}

void App::geste_decoupage(const Geste &g, const dessin::Vue &vue)
{
    using T = Geste::Type;
    const QPointF origine(g.origine.x, g.origine.y), position(g.position.x, g.position.y);
    if (g.type == T::DebutGlisse) {
        const double tolerance = cadre_image::PRISE_BORD / vue.echelle;
        m_prise = decoupage.cadre ? cadre_image::prise_sous(*decoupage.cadre, origine, tolerance) : 0;
        if (!m_prise)
            m_prise = cadre_image::Nouveau;
        m_cadre_depart = decoupage.cadre.value_or(QRectF());
    } else if (g.type != T::Glisse && g.type != T::FinGlisse) {
        return;
    }
    if (!m_prise)
        return;
    decoupage.cadre = cadre_image::glisse(m_prise, m_cadre_depart, origine, position, dimensions());
    if (g.type == T::FinGlisse) {
        if (!cadre_image::assez_grand(*decoupage.cadre)) {
            if (m_prise == cadre_image::Nouveau)
                decoupage.cadre.reset();
            else
                decoupage.cadre = m_cadre_depart;
        }
        m_prise = 0;
    }
}

// ------------------------------------------------------------------------------------------------
// App : la lecture
// ------------------------------------------------------------------------------------------------

void App::bascule_lecture()
{
    if (lecture_en_cours()) {
        arrete_lecture();
        return;
    }
    if (!video || !controle_image_actif() || nombre_images_video < 2)
        return;
    // à la fin de l'intervalle (ou de la vidéo), la lecture reprend au début
    if (index == fin_decoupe() || index >= nombre_images_video)
        change_image(debut_decoupe());
    prepare_objet_de_l_image();
    regle_minuterie_lecture();
    m_lecture.start();
}

void App::arrete_lecture()
{
    m_lecture.stop();
}

void App::change_vitesse_lecture(double vitesse)
{
    vitesse_lecture = vitesse > 0.0 ? vitesse : 1.0;
    regle_minuterie_lecture();
}

void App::regle_minuterie_lecture()
{
    const double cadence = video && video->info.cadence_lecture > 0.0 ? video->info.cadence_lecture : 25.0;
    m_lecture.setInterval(std::max(1, static_cast<int>(std::lround(1000.0 / (cadence * vitesse_lecture)))));
}

void App::avance_lecture()
{
    if (!video || !controle_image_actif()) {
        arrete_lecture();
        rafraichit();
        return;
    }
    // La lecture tourne en boucle sur l'intervalle choisi. Pendant le réglage, une image placée après
    // la fin continue jusqu'au bout de la vidéo avant de revenir au début.
    const bool au_bout = index == fin_decoupe() || index >= nombre_images_video;
    change_image(au_bout ? debut_decoupe() : index + 1);
    prepare_objet_de_l_image();
    rafraichit();
    if (image.isNull()) {
        arrete_lecture();
        return;
    }
    // Décoder l'image suivante pendant que celle-ci s'affiche.
    const bool fin = index == fin_decoupe() || index >= nombre_images_video;
    video->anticipe(fin ? debut_decoupe() : index + 1);
}

// ------------------------------------------------------------------------------------------------
// PanneauDecoupage
// ------------------------------------------------------------------------------------------------

PanneauDecoupage::PanneauDecoupage(App &app, QWidget *parent)
    : QWidget(parent)
    , m_app(app)
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    const auto etiquette = [this] {
        auto *e = new QLabel(this);
        e->setWordWrap(true);
        return e;
    };
    const auto bouton = [this](icones::Commande commande, auto action) {
        auto *b = new QPushButton(icones::commande(commande), QString(), this);
        connect(b, &QPushButton::clicked, this, [this, action] {
            action();
            m_app.rafraichit();
        });
        return b;
    };
    m_regarder = etiquette();
    m_t_duree = etiquette();
    dessin::demi_gras(m_t_duree);
    m_debut = bouton(icones::Commande::Debut, [this] { m_app.fixe_debut(); });
    m_fin = bouton(icones::Commande::Fin, [this] { m_app.fixe_fin(); });
    auto *ligne = new QHBoxLayout();
    ligne->addWidget(m_debut);
    ligne->addWidget(m_fin);
    ligne->addStretch(1);
    m_duree = etiquette();
    m_toute = bouton(icones::Commande::Recommencer, [this] { m_app.toute_la_duree(); });
    m_t_cadre = etiquette();
    dessin::demi_gras(m_t_cadre);
    m_consigne_cadre = etiquette();
    m_cadre = etiquette();
    m_effacer = bouton(icones::Commande::Fermer, [this] { m_app.efface_cadre(); });
    m_remarque = etiquette();
    dessin::discret(m_remarque);

    l->addWidget(m_regarder);
    l->addSpacing(8);
    l->addWidget(m_t_duree);
    l->addLayout(ligne);
    l->addWidget(m_duree);
    l->addWidget(m_toute, 0, Qt::AlignLeft);
    l->addSpacing(8);
    l->addWidget(m_t_cadre);
    l->addWidget(m_consigne_cadre);
    l->addWidget(m_cadre);
    l->addWidget(m_effacer, 0, Qt::AlignLeft);
    l->addSpacing(8);
    l->addWidget(m_remarque);
}

void PanneauDecoupage::actualise()
{
    const App &a = m_app;
    const bool actif = a.decoupage_en_cours();
    const int n = a.nombre_images_video;
    m_regarder->setText(trad("Regardez d'abord toute la vidéo avec le bouton Lecture sous l'image, ou avec la glissière."));
    m_t_duree->setText(trad("Début et fin du mouvement"));
    m_debut->setText(trad("Début ici"));
    m_debut->setToolTip(trad("L'image affichée devient la première image étudiée"));
    m_fin->setText(trad("Fin ici"));
    m_fin->setToolTip(trad("L'image affichée devient la dernière image étudiée"));
    const int debut = a.debut_decoupe(), fin = a.fin_decoupe();
    if (a.duree_decoupee()) {
        const double duree = a.pointage.nombre_images() >= fin ? a.pointage.date(fin - 1) - a.pointage.date(debut - 1)
                                                                : (fin - debut) / a.cadence_prise_de_vue;
        m_duree->setText(trad("Images {} à {} sur {} ({} s)", debut, fin, n, nombre_local(duree, 3)));
        dessin::colore(m_duree, dessin::Ton::Reussite);
    } else {
        m_duree->setText(trad("Toute la vidéo : {} images", n));
        dessin::colore(m_duree, dessin::Ton::Discret);
    }
    m_toute->setText(trad("Toute la vidéo"));
    m_toute->setToolTip(trad("Garder toutes les images de la vidéo"));
    m_t_cadre->setText(trad("Zone utile de l'image"));
    m_consigne_cadre->setText(trad("Tracez un cadre autour de la zone où le mobile se déplace, sans oublier l'étalon "
                                   "de longueur. Relancez la lecture : le mobile ne doit jamais sortir du cadre."));
    if (a.decoupage.cadre) {
        const QSize d = a.dimensions();
        m_cadre->setText(trad("Cadre de {} × {} px, sur {} × {} px", qRound(a.decoupage.cadre->width()),
                              qRound(a.decoupage.cadre->height()), d.width(), d.height()));
        dessin::colore(m_cadre, dessin::Ton::Reussite);
    } else {
        m_cadre->setText(trad("Pas de cadre : toute l'image est gardée."));
        dessin::colore(m_cadre, dessin::Ton::Discret);
    }
    m_effacer->setText(trad("Effacer le cadre"));
    m_remarque->setText(trad("Facultatif. Les coordonnées et les dates ne changent pas. Pour changer le cadre, "
                             "revenez à cette étape."));
    m_debut->setEnabled(actif && a.image_affichee());
    m_fin->setEnabled(actif && a.image_affichee());
    m_toute->setEnabled(actif && a.duree_decoupee());
    m_effacer->setEnabled(actif && a.decoupage.cadre.has_value());
}
