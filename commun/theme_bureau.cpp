// Les quatre logiciels suivent le même réglage du bureau.
// Chaque logiciel conserve le dessin de ses propres boutons et pictogrammes.
#include "theme_bureau.h"

#include <QApplication>
#include <QPalette>
#include <QStyleHints>

#include <optional>

#ifdef MEVSUITE_PORTAIL
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#endif

using namespace Qt::StringLiterals;

namespace mevsuite {

namespace {

/// choix du bouton (`Unknown` : thème du bureau)
Qt::ColorScheme g_choixUtilisateur = Qt::ColorScheme::Unknown;
/// thème du bureau lu auprès du portail (vide : Qt le cherche lui-même)
std::optional<Qt::ColorScheme> g_themeBureau;
/// vrai si une palette a été imposée, faute d'être fournie par le style
bool g_paletteImposee = false;

/// Le thème sombre de la suite, plus sombre que ceux des styles de Qt : fond presque noir, boutons et
/// bordures encore visibles
QPalette palette_sombre()
{
    QPalette p(QColor(50, 51, 55));
    p.setColor(QPalette::Window, QColor(32, 33, 36));
    p.setColor(QPalette::Base, QColor(22, 23, 25));
    p.setColor(QPalette::AlternateBase, QColor(30, 31, 34));
    p.setColor(QPalette::Light, QColor(78, 80, 86));
    p.setColor(QPalette::Midlight, QColor(62, 64, 69));
    p.setColor(QPalette::Mid, QColor(70, 72, 78));
    p.setColor(QPalette::Dark, QColor(18, 18, 20));
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Text, QColor(235, 235, 235));
    p.setColor(QPalette::WindowText, QColor(232, 232, 232));
    p.setColor(QPalette::ButtonText, QColor(232, 232, 232));
    p.setColor(QPalette::PlaceholderText, QColor(140, 142, 148));
    p.setColor(QPalette::ToolTipBase, QColor(50, 51, 55));
    p.setColor(QPalette::ToolTipText, QColor(235, 235, 235));
    p.setColor(QPalette::Highlight, QColor(53, 132, 228));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor(120, 174, 237));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, QColor(110, 110, 115));
    return p;
}

QPalette palette_claire()
{
    QPalette p(QColor(239, 239, 239));
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, QColor(245, 245, 245));
    p.setColor(QPalette::Text, QColor(20, 20, 20));
    p.setColor(QPalette::WindowText, QColor(20, 20, 20));
    p.setColor(QPalette::ButtonText, QColor(20, 20, 20));
    p.setColor(QPalette::PlaceholderText, QColor(120, 120, 120));
    p.setColor(QPalette::ToolTipBase, QColor(255, 255, 220));
    p.setColor(QPalette::ToolTipText, Qt::black);
    p.setColor(QPalette::Highlight, QColor(53, 132, 228));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor(26, 95, 180));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, QColor(150, 150, 150));
    return p;
}

/// le thème demandé à Qt : celui du bouton, sinon celui du bureau (`Unknown` : Qt le cherche lui-même)
Qt::ColorScheme theme_demande()
{
    if (g_choixUtilisateur != Qt::ColorScheme::Unknown)
        return g_choixUtilisateur;
    return g_themeBureau.value_or(Qt::ColorScheme::Unknown);
}

/// Thème sombre : toujours la palette de la suite. Thème clair : celle du style, sauf si elle est
/// sombre (certains thèmes de Qt ignorent la demande, comme « xdgdesktopportal »).
void ajuste_palette()
{
    if (g_paletteImposee) {
        // une palette sans rôle imposé : celle du style revient
        QApplication::setPalette(QPalette());
        g_paletteImposee = false;
    }
    Qt::ColorScheme schema = theme_demande();
    if (schema == Qt::ColorScheme::Unknown)
        schema = QGuiApplication::styleHints()->colorScheme();
    if (schema == Qt::ColorScheme::Unknown)
        return;
    const bool sombre = schema == Qt::ColorScheme::Dark;
    const QPalette palette = QApplication::palette();
    const bool texteClair = palette.color(QPalette::WindowText).lightness() > palette.color(QPalette::Window).lightness();
    if (sombre || texteClair) {
        QApplication::setPalette(sombre ? palette_sombre() : palette_claire());
        g_paletteImposee = true;
    }
}

void applique()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme(theme_demande());
#endif
    ajuste_palette();
}

#ifdef MEVSUITE_PORTAIL

const QString SERVICE_PORTAIL = u"org.freedesktop.portal.Desktop"_s;
const QString CHEMIN_PORTAIL = u"/org/freedesktop/portal/desktop"_s;
const QString REGLAGES_PORTAIL = u"org.freedesktop.portal.Settings"_s;
const QString APPARENCE = u"org.freedesktop.appearance"_s;
const QString SCHEMA = u"color-scheme"_s;

/// le réglage « color-scheme » du portail : 1 = sombre, 2 = clair, 0 = sans préférence
Qt::ColorScheme depuis_portail(QVariant valeur)
{
    while (valeur.canConvert<QDBusVariant>())
        valeur = valeur.value<QDBusVariant>().variant();
    switch (valeur.toUInt()) {
    case 1: return Qt::ColorScheme::Dark;
    case 2: return Qt::ColorScheme::Light;
    default: return Qt::ColorScheme::Unknown;
    }
}

/// le réglage du bureau, lu auprès du portail (GNOME, KDE…) ; rien si le portail ne répond pas
std::optional<Qt::ColorScheme> lit_portail()
{
    // `ReadOne` (portails récents), sinon `Read`, qui renvoie la valeur dans un variant de plus
    for (const QString &methode : {u"ReadOne"_s, u"Read"_s}) {
        QDBusMessage appel = QDBusMessage::createMethodCall(SERVICE_PORTAIL, CHEMIN_PORTAIL, REGLAGES_PORTAIL, methode);
        appel << APPARENCE << SCHEMA;
        const QDBusReply<QVariant> reponse = QDBusConnection::sessionBus().call(appel, QDBus::Block, 1000);
        if (reponse.isValid())
            return depuis_portail(reponse.value());
    }
    return std::nullopt;
}

/// suit les changements du réglage du bureau pendant que le programme tourne
class VeillePortail : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

public Q_SLOTS:
    void reglage_change(const QString &espace, const QString &cle, const QDBusVariant &valeur)
    {
        if (espace == APPARENCE && cle == SCHEMA) {
            g_themeBureau = depuis_portail(valeur.variant());
            applique();
        }
    }
};

#endif

/// lit le thème du bureau et s'abonne à ses changements (une seule fois)
void suit_le_bureau()
{
    static bool suivi = false;
    if (suivi)
        return;
    suivi = true;
    // signal émis avant que Qt change la palette : elle est vérifiée ensuite
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, [] { ajuste_palette(); },
                     Qt::QueuedConnection);
#ifdef MEVSUITE_PORTAIL
    // Sous Linux, Qt ne lit pas toujours le réglage du bureau (GNOME en sombre vu comme clair) : on
    // le demande au portail. Ailleurs, Qt suit le système tout seul.
    g_themeBureau = lit_portail();
    if (g_themeBureau) {
        QDBusConnection::sessionBus().connect(SERVICE_PORTAIL, CHEMIN_PORTAIL, REGLAGES_PORTAIL, u"SettingChanged"_s,
                                              new VeillePortail(qApp),
                                              SLOT(reglage_change(QString, QString, QDBusVariant)));
    }
#endif
}

} // namespace

void choisit_theme(Qt::ColorScheme choix)
{
    suit_le_bureau();
    g_choixUtilisateur = choix;
    applique();
}

Qt::ColorScheme theme_choisi()
{
    return g_choixUtilisateur;
}

} // namespace mevsuite

#ifdef MEVSUITE_PORTAIL
#include "theme_bureau.moc"
#endif
