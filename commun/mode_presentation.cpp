#include "mode_presentation.h"

#include <QKeyEvent>
#include <QMainWindow>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace mevsuite {

namespace {

QIcon ecran_projection()
{
    QPixmap image(64, 64);
    image.fill(Qt::transparent);
    QPainter dessin(&image);
    dessin.setRenderHint(QPainter::Antialiasing);
    dessin.setPen(QPen(QColor(54, 138, 195), 5, Qt::SolidLine, Qt::RoundCap));
    dessin.drawRoundedRect(6, 9, 52, 33, 3, 3);
    dessin.drawLine(32, 42, 32, 55);
    dessin.drawLine(20, 55, 44, 55);
    return QIcon(image);
}

} // namespace

ModePresentation::ModePresentation(QMainWindow &fenetre)
    : QAction(&fenetre), m_fenetre(fenetre)
{
    setObjectName(u"modePresentation"_s);
    setCheckable(true);
    setAutoRepeat(false);
    setIcon(ecran_projection());
    // F11 seul est déjà utilisé par le pointage vidéo de MeVCine.
    setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F11));
    traduit(false);
    connect(this, &QAction::toggled, this, &ModePresentation::bascule);
    fenetre.installEventFilter(this);
}

void ModePresentation::traduit(bool anglais)
{
    setText(anglais ? u"Presentation mode"_s : u"Mode présentation"_s);
    setToolTip(anglais ? u"Full screen with larger text. Press Ctrl+F11 to return."_s
                       : u"Plein écran avec texte agrandi. Ctrl+F11 pour revenir à la fenêtre."_s);
}

void ModePresentation::bascule(bool actif)
{
    m_zoomTemporaire.reset();
    if (actif) {
        m_etaitMaximisee = m_fenetre.isMaximized();
        m_fenetre.showFullScreen();
    } else if (m_fenetre.isFullScreen()) {
        if (m_etaitMaximisee)
            m_fenetre.showMaximized();
        else
            m_fenetre.showNormal();
    }
}

double ModePresentation::zoom_voulu(double zoomHabituel) const
{
    if (!isChecked())
        return zoomHabituel;
    constexpr double facteurProjection = 1.20;
    return m_zoomTemporaire.value_or(zoomHabituel * facteurProjection);
}

double ModePresentation::zoom_affiche(double zoomHabituel, double maximum) const
{
    // Une fenêtre trop étroite limite l'affichage sans changer le réglage choisi.
    return std::min(zoom_voulu(zoomHabituel), maximum);
}

double ModePresentation::prochain_zoom(CommandeZoom commande, double zoomActuel, double zoomHabituel) const
{
    // Par pas de dix points, par exemple de 120 % à 130 %.
    if (commande == CommandeZoom::TailleNormale)
        return 1.0;
    if (commande == CommandeZoom::Reduire)
        return std::round(zoomActuel * 10.0 - 1.0) / 10.0;

    // Ctrl + ne doit jamais abaisser un réglage limité par la largeur de la fenêtre.
    const double suivant = std::round(zoomActuel * 10.0 + 1.0) / 10.0;
    return std::max(suivant, zoom_voulu(zoomHabituel));
}

QList<QAction *> ModePresentation::installe_raccourcis_zoom(std::function<void(CommandeZoom)> executer)
{
    const auto raccourci = [this, executer](const QKeySequence &touches, CommandeZoom commande) {
        auto *action = new QAction(&m_fenetre);
        action->setShortcut(touches);
        connect(action, &QAction::triggered, this, [executer, commande] { executer(commande); });
        m_fenetre.addAction(action);
        return action;
    };
    return {
        raccourci(QKeySequence::ZoomIn, CommandeZoom::Agrandir),
        raccourci(QKeySequence(Qt::CTRL | Qt::Key_Equal), CommandeZoom::Agrandir),
        raccourci(QKeySequence::ZoomOut, CommandeZoom::Reduire),
        raccourci(QKeySequence(Qt::CTRL | Qt::Key_0), CommandeZoom::TailleNormale),
    };
}

bool ModePresentation::maximisee_hors_presentation() const
{
    return isChecked() ? m_etaitMaximisee : m_fenetre.isMaximized();
}

bool ModePresentation::eventFilter(QObject *objet, QEvent *evenement)
{
    if (objet != &m_fenetre || !isChecked())
        return false;
    // Le bureau peut lui-même faire quitter le plein écran. Qt peut transmettre
    // plusieurs états intermédiaires de suite. Lire celui qui reste après la transition.
    if (evenement->type() == QEvent::WindowStateChange && !m_fenetre.isFullScreen()) {
        QTimer::singleShot(0, this, [this] {
            if (!m_fenetre.isFullScreen() && !m_fenetre.isMinimized())
                setChecked(false);
        });
    }

    // Un éditeur ou un graphique a d'abord la possibilité d'annuler le geste en cours.
    if (evenement->type() == QEvent::KeyPress) {
        const auto *touche = static_cast<QKeyEvent *>(evenement);
        if (touche->key() == Qt::Key_Escape && touche->modifiers() == Qt::NoModifier) {
            setChecked(false);
            return true;
        }
    }
    return false;
}

QFont police_interface(QFont police, double zoom)
{
    if (police.pointSizeF() > 0.0)
        police.setPointSizeF(police.pointSizeF() * zoom);
    else
        police.setPixelSize(std::max(1, qRound(police.pixelSize() * zoom)));
    return police;
}

} // namespace mevsuite
