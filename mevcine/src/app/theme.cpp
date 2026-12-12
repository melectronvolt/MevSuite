#include "theme.h"

#include "icones.h"

#include "style_menu.h"
#include "theme_bureau.h"

#include <QApplication>

using namespace Qt::StringLiterals;

namespace theme {

namespace {

class SuiteStyle : public mevsuite::StyleMenu {
public:
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override
    {
        // Les dialogues standard utilisent les mêmes pictogrammes que les boutons MeVCine.
        if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
            return 1;
        return QProxyStyle::styleHint(hint, option, widget, data);
    }

    QIcon standardIcon(StandardPixmap icon, const QStyleOption *option, const QWidget *widget) const override
    {
        // icônes des messages : les pastilles de la barre d'état, dessinées comme le reste
        switch (icon) {
        case SP_DialogOkButton: case SP_DialogApplyButton: case SP_DialogYesButton: return icones::commande(icones::Commande::Valider);
        case SP_DialogCancelButton: case SP_DialogCloseButton: case SP_DialogNoButton: return icones::commande(icones::Commande::Fermer);
        case SP_DialogDiscardButton: case SP_TrashIcon: return icones::commande(icones::Commande::Supprimer);
        case SP_DialogOpenButton: return icones::commande(icones::Commande::OuvrirProjet);
        case SP_DialogSaveButton: return icones::commande(icones::Commande::Enregistrer);
        case SP_MessageBoxInformation: return icones::statut(icones::Statut::Info);
        case SP_MessageBoxWarning: return icones::statut(icones::Statut::Attention);
        case SP_MessageBoxCritical: return icones::statut(icones::Statut::Erreur);
        case SP_MessageBoxQuestion: return icones::question();
        default: return QProxyStyle::standardIcon(icon, option, widget);
        }
    }
};

} // namespace

void choisit(Qt::ColorScheme choix)
{
    // Installer le style avant de changer la palette, car Qt la réinitialise à cette occasion.
    if (!dynamic_cast<SuiteStyle *>(QApplication::style()))
        QApplication::setStyle(new SuiteStyle);
    mevsuite::choisit_theme(choix);
}

Qt::ColorScheme depuis_texte(const QString &texte)
{
    // « clair » et « sombre » sont acceptés aussi
    const QString t = texte.trimmed().toLower();
    if (t == u"dark" || t == u"sombre")
        return Qt::ColorScheme::Dark;
    if (t == u"light" || t == u"clair")
        return Qt::ColorScheme::Light;
    return Qt::ColorScheme::Unknown;
}

QString en_texte(Qt::ColorScheme choix)
{
    switch (choix) {
    case Qt::ColorScheme::Dark: return u"dark"_s;
    case Qt::ColorScheme::Light: return u"light"_s;
    default: return u"auto"_s;
    }
}

} // namespace theme
