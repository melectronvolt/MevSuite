#include "theme.h"

#include "icons.h"

#include "style_menu.h"
#include "theme_bureau.h"

#include <QApplication>

namespace theme {

namespace {

class SuiteStyle : public mevsuite::StyleMenu {
public:
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override
    {
        // boutons des boîtes de dialogue sans icône : celles du thème du bureau juraient avec le reste
        if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
            return 0;
        return QProxyStyle::styleHint(hint, option, widget, data);
    }

    QIcon standardIcon(StandardPixmap icon, const QStyleOption *option, const QWidget *widget) const override
    {
        // icônes des messages : les pastilles de la barre d'état, dessinées comme le reste
        switch (icon) {
        case SP_MessageBoxInformation: return icons::etat(icons::Status::Info);
        case SP_MessageBoxWarning: return icons::etat(icons::Status::Warning);
        case SP_MessageBoxCritical: return icons::etat(icons::Status::Error);
        case SP_MessageBoxQuestion: return icons::question();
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

} // namespace theme
