#include "app/theme.h"

#include "app/icons.h"
#include "style_menu.h"
#include "theme_bureau.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFontDatabase>
#include <QLayout>
#include <QPainter>
#include <QStyleFactory>
#include <QStyleOption>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace theme {

namespace {

/// Agrandissement de l'interface.
double g_zoom = 1.0;

// Tailles données à 100 %, gardées dans les propriétés des widgets pour `rescale`.
constexpr char MIN_W[] = "mevreg_minimumWidth";
constexpr char MAX_W[] = "mevreg_maximumWidth";
constexpr char MIN_SIZE[] = "mevreg_minimumSize";
constexpr char FIXED_SIZE[] = "mevreg_fixedSize";
constexpr char FIXED_H[] = "mevreg_fixedHeight";
constexpr char ICON_SIZE[] = "mevreg_iconSize";
constexpr char FONT_FACTOR[] = "mevreg_fontFactor";
constexpr char FONT_WEIGHT[] = "mevreg_fontWeight";

bool palette_sombre(const QPalette &p)
{
    return p.color(QPalette::WindowText).lightness() > p.color(QPalette::Window).lightness();
}

/// Couleur opaque : une couleur translucide de la palette (PlaceholderText de certains styles) est
/// mélangée au fond de la fenêtre, pour servir aussi dans les textes HTML.
QColor opaque(QColor c)
{
    if (c.alpha() == 255)
        return c;
    const QColor bg = QApplication::palette().color(QPalette::Window);
    const double a = c.alphaF();
    return QColor::fromRgbF(float(c.redF() * a + bg.redF() * (1 - a)), float(c.greenF() * a + bg.greenF() * (1 - a)),
                            float(c.blueF() * a + bg.blueF() * (1 - a)));
}

/// Style Fusion, et séparations des fenêtres ancrées de la suite : un filet couleur Mid (Highlight
/// au survol) au milieu d'une bande de la couleur de la fenêtre, assez large pour être saisie à la
/// souris. Pas de feuille de style pour l'application : elle empêcherait les fenêtres ancrées de
/// transmettre leur palette (fond des panneaux) à leur contenu.
class SuiteStyle : public mevsuite::StyleMenu {
public:
    SuiteStyle() : StyleMenu(QStyleFactory::create(u"Fusion"_s)) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        const bool arrow = element == PE_IndicatorArrowUp || element == PE_IndicatorArrowDown || element == PE_IndicatorArrowLeft
                           || element == PE_IndicatorArrowRight;
        if (arrow && zoom() != 1.0) {
            // Flèches (menus des boutons, sections dépliables) : Fusion les dessine de 8 px au plus,
            // minuscules une fois l'interface agrandie ; même triangle, à l'agrandissement en cours.
            const QRectF r = option->rect;
            const double s = std::min(8.0 * zoom(), std::min(r.width(), r.height()));
            if (s <= 1.0)
                return;
            const QPointF c = r.center();
            QPolygonF t;
            switch (element) {
            case PE_IndicatorArrowUp: t << c + QPointF(-s / 2, s / 4) << c + QPointF(s / 2, s / 4) << c + QPointF(0, -s / 4); break;
            case PE_IndicatorArrowDown: t << c + QPointF(-s / 2, -s / 4) << c + QPointF(s / 2, -s / 4) << c + QPointF(0, s / 4); break;
            case PE_IndicatorArrowLeft: t << c + QPointF(s / 4, -s / 2) << c + QPointF(s / 4, s / 2) << c + QPointF(-s / 4, 0); break;
            default: t << c + QPointF(-s / 4, -s / 2) << c + QPointF(-s / 4, s / 2) << c + QPointF(s / 4, 0); break;
            }
            QColor color = option->palette.windowText().color();
            color.setAlpha(160);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            painter->drawPolygon(t);
            painter->restore();
            return;
        }
        if (element != PE_IndicatorDockWidgetResizeHandle) {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }
        const QRect r = option->rect;
        painter->fillRect(r, option->palette.color(QPalette::Window));
        // State_Horizontal : séparation horizontale, entre deux fenêtres l'une au-dessus de l'autre
        const QRect line = (option->state & State_Horizontal) ? QRect(r.left(), r.top() + r.height() / 2, r.width(), 1)
                                                              : QRect(r.left() + r.width() / 2, r.top(), 1, r.height());
        painter->fillRect(line, option->palette.color((option->state & State_MouseOver) ? QPalette::Highlight : QPalette::Mid));
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        // Une mesure demandée par le style lui-même pour en calculer une autre (la taille des
        // icônes d'onglets d'après celle des petites icônes…) n'est pas agrandie : seul le résultat
        // l'est, une fois.
        static thread_local int depth = 0;
        const bool nested = depth > 0;
        if (metric == PM_DockWidgetSeparatorExtent)
            return nested ? 5 : px(5);
        ++depth;
        const int value = QProxyStyle::pixelMetric(metric, option, widget);
        --depth;
        // agrandissement de l'interface : icônes, cases, barres de défilement, marges et
        // espacements suivent la police ; les traits (cadres, bordures) restent fins
        return !nested && agrandi(metric) ? px(value) : value;
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *p, const QWidget *widget) const override
    {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (element != CE_MenuBarItem || !item || item->icon.isNull() || item->text.isEmpty()) {
            StyleMenu::drawControl(element, option, p, widget);
            return;
        }
        const int side = pixelMetric(PM_SmallIconSize, option, widget);
        QStyleOptionMenuItem background = *item;
        background.text.clear();
        background.icon = {};
        QProxyStyle::drawControl(element, &background, p, widget);
        const int gap = px(5);
        const int width = item->fontMetrics.size(Qt::TextShowMnemonic, item->text).width();
        const QRect r = item->rect;
        const int start = r.x() + (r.width() - side - gap - width) / 2;
        const QRect icon(start, r.y() + (r.height() - side) / 2, side, side);
        const QRect label(start + side + gap, r.y(), width, r.height());
        const bool enabled = item->state.testFlag(State_Enabled);
        item->icon.paint(p, visualRect(item->direction, r, icon), Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        const int mnemonic = styleHint(SH_UnderlineShortcut, item, widget, nullptr) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic;
        drawItemText(p, visualRect(item->direction, r, label), Qt::AlignCenter | mnemonic, item->palette, enabled, item->text, QPalette::ButtonText);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override
    {
        QSize content = size;
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (type == CT_MenuBarItem && item && !item->icon.isNull() && !item->text.isEmpty()) {
            const int side = pixelMetric(PM_SmallIconSize, option, widget);
            const QSize label = item->fontMetrics.size(Qt::TextShowMnemonic, item->text);
            content = QSize(side + px(5) + label.width(), std::max(side, label.height()));
        }
        return StyleMenu::sizeFromContents(type, option, content, widget);
    }

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override
    {
        if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
            return 1;
        return QProxyStyle::styleHint(hint, option, widget, data);
    }

    QIcon standardIcon(StandardPixmap icon, const QStyleOption *option, const QWidget *widget) const override
    {
        // icônes des messages : les pastilles de la barre d'état, dessinées comme le reste
        switch (icon) {
        case SP_DialogOkButton:
        case SP_DialogYesButton:
        case SP_DialogApplyButton: return icons::obtient("check");
        case SP_DialogCancelButton:
        case SP_DialogCloseButton:
        case SP_DialogNoButton: return icons::obtient("close");
        case SP_DialogSaveButton: return icons::obtient("save");
        case SP_DialogDiscardButton: return icons::obtient("trash");
        case SP_DialogOpenButton: return icons::obtient("open");
        case SP_DialogHelpButton: return icons::obtient("help");
        case SP_DialogResetButton: return icons::obtient("restore");
        case SP_MessageBoxInformation: return icons::etat(icons::Status::Info);
        case SP_MessageBoxWarning: return icons::etat(icons::Status::Warning);
        case SP_MessageBoxCritical: return icons::etat(icons::Status::Error);
        case SP_MessageBoxQuestion: return icons::question();
        default: return QProxyStyle::standardIcon(icon, option, widget);
        }
    }
private:
    static bool agrandi(PixelMetric metric)
    {
        switch (metric) {
        case PM_ButtonMargin:
        case PM_ButtonIconSize:
        case PM_SmallIconSize:
        case PM_LargeIconSize:
        case PM_ToolBarIconSize:
        case PM_TabBarIconSize:
        case PM_ListViewIconSize:
        case PM_IconViewIconSize:
        case PM_MessageBoxIconSize:
        case PM_IndicatorWidth:
        case PM_IndicatorHeight:
        case PM_ExclusiveIndicatorWidth:
        case PM_ExclusiveIndicatorHeight:
        case PM_CheckBoxLabelSpacing:
        case PM_RadioButtonLabelSpacing:
        case PM_MenuButtonIndicator:
        case PM_ScrollBarExtent:
        case PM_ScrollBarSliderMin:
        case PM_SliderThickness:
        case PM_SliderLength:
        case PM_SliderControlThickness:
        case PM_SliderTickmarkOffset:
        case PM_SplitterWidth:
        case PM_DockWidgetTitleMargin:
        case PM_DockWidgetTitleBarButtonMargin:
        case PM_TitleBarHeight:
        case PM_TitleBarButtonIconSize:
        case PM_TitleBarButtonSize:
        case PM_TabBarTabHSpace:
        case PM_TabBarTabVSpace:
        case PM_TabBarScrollButtonWidth:
        case PM_TabCloseIndicatorWidth:
        case PM_TabCloseIndicatorHeight:
        case PM_HeaderMargin:
        case PM_HeaderMarkSize:
        case PM_HeaderGripMargin:
        case PM_HeaderDefaultSectionSizeHorizontal:
        case PM_HeaderDefaultSectionSizeVertical:
        case PM_MenuHMargin:
        case PM_MenuVMargin:
        case PM_MenuBarItemSpacing:
        case PM_MenuBarHMargin:
        case PM_MenuBarVMargin:
        case PM_MenuScrollerHeight:
        case PM_ToolBarItemSpacing:
        case PM_ToolBarItemMargin:
        case PM_ToolBarSeparatorExtent:
        case PM_ToolBarExtensionExtent:
        case PM_ToolBarHandleExtent:
        case PM_LayoutLeftMargin:
        case PM_LayoutTopMargin:
        case PM_LayoutRightMargin:
        case PM_LayoutBottomMargin:
        case PM_LayoutHorizontalSpacing:
        case PM_LayoutVerticalSpacing:
        case PM_TreeViewIndentation:
            return true;
        default:
            return false;
        }
    }
};

} // namespace

void initialise()
{
    QApplication::setStyle(new SuiteStyle);
    mevsuite::choisit_theme(mevsuite::theme_choisi());
}

void choisit(Qt::ColorScheme choix)
{
    mevsuite::choisit_theme(choix);
}

Qt::ColorScheme choix()
{
    return mevsuite::theme_choisi();
}

bool est_sombre()
{
    return palette_sombre(QApplication::palette());
}

QColor accent()
{
    return est_sombre() ? QColor(108, 168, 240) : QColor(31, 111, 180);
}

QColor couleur_erreur()
{
    return est_sombre() ? QColor(255, 90, 90) : QColor(200, 0, 0);
}

QColor couleur_attention()
{
    return est_sombre() ? QColor(255, 143, 0) : QColor(200, 90, 0);
}

QColor couleur_reussite()
{
    return est_sombre() ? QColor(110, 215, 130) : QColor(20, 125, 55);
}

QColor couleur_attenuee()
{
    return opaque(QApplication::palette().color(QPalette::PlaceholderText));
}

QColor couleur_panneau()
{
    return QApplication::palette().color(QPalette::Window).darker(est_sombre() ? 125 : 104);
}

QColor couleur_type(bool calculated, bool uncertainty)
{
    const bool dark = est_sombre();
    if (uncertainty)
        return dark ? QColor(216, 168, 152) : QColor(140, 86, 75);
    if (calculated)
        return dark ? QColor(140, 208, 140) : QColor(44, 128, 44);
    return dark ? QColor(140, 184, 240) : QColor(31, 95, 164);
}

TableColors couleurs_tableur()
{
    const QColor weak = couleur_attenuee();
    if (est_sombre()) {
        return {QColor(38, 40, 44), QColor(27, 36, 30), QColor(52, 54, 59), QColor(60, 120, 200, 96), QColor(108, 168, 240),
                couleur_erreur(), QColor(235, 235, 235), weak};
    }
    return {QColor(233, 237, 242), QColor(238, 246, 238), QColor(220, 224, 230), QColor(60, 120, 200, 64), QColor(31, 111, 180),
            couleur_erreur(), QColor(26, 26, 26), weak};
}

// --- agrandissement --------------------------------------------------------------------------

double zoom()
{
    return g_zoom;
}

void definit_zoom(double z)
{
    g_zoom = z > 0.0 ? z : 1.0;
}

int px(double length)
{
    return static_cast<int>(std::lround(length * g_zoom));
}

QSize px(QSize size)
{
    return {px(size.width()), px(size.height())};
}

QFont police_fixe()
{
    QFont f;
    f.setFamilies(QFontDatabase::systemFont(QFontDatabase::FixedFont).families());
    f.setStyleHint(QFont::Monospace);
    return f;
}

namespace {

/// Largeur minimale : celle donnée (à l'agrandissement en cours), et pas moins que ce que demande
/// la disposition du widget.
void ajuste_largeur_min(QWidget *w)
{
    const QVariant v = w->property(MIN_W);
    if (!v.isValid())
        return;
    int width = px(v.toInt());
    if (const QLayout *l = w->layout())
        width = std::max(width, l->totalMinimumSize().width());
    if (w->minimumWidth() != width)
        w->setMinimumWidth(width);
}

/// Revoit la largeur minimale d'un widget quand sa disposition change (page reconstruite, police
/// agrandie) ; la disposition est déjà recalculée quand le filtre reçoit l'événement.
class MinimumKeeper : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::LayoutRequest && watched->isWidgetType())
            ajuste_largeur_min(static_cast<QWidget *>(watched));
        return false;
    }
};

MinimumKeeper *gardien()
{
    static auto *k = new MinimumKeeper(qApp);
    return k;
}

/// Applique les tailles relatives gardées dans les propriétés du widget.
void applique(QWidget *w)
{
    ajuste_largeur_min(w);
    if (const QVariant v = w->property(MAX_W); v.isValid())
        w->setMaximumWidth(px(v.toInt()));
    if (const QVariant v = w->property(MIN_SIZE); v.isValid())
        w->setMinimumSize(px(v.toSize()));
    if (const QVariant v = w->property(FIXED_SIZE); v.isValid())
        w->setFixedSize(px(v.toSize()));
    if (const QVariant v = w->property(FIXED_H); v.isValid())
        w->setFixedHeight(px(v.toInt()));
    if (const QVariant v = w->property(ICON_SIZE); v.isValid())
        if (auto *b = qobject_cast<QAbstractButton *>(w))
            b->setIconSize(px(v.toSize()));
    if (const QVariant v = w->property(FONT_FACTOR); v.isValid()) {
        // seules la taille et la graisse sont imposées : la famille suit celle de l'interface
        const QFont base = QApplication::font();
        QFont f;
        if (base.pointSizeF() > 0.0)
            f.setPointSizeF(base.pointSizeF() * v.toDouble());
        else
            f.setPixelSize(std::max(1, static_cast<int>(std::lround(base.pixelSize() * v.toDouble()))));
        f.setWeight(static_cast<QFont::Weight>(w->property(FONT_WEIGHT).toInt()));
        w->setFont(f);
    }
}

void retient(QWidget *w, const char *name, const QVariant &value)
{
    w->setProperty(name, value);
    applique(w);
}

} // namespace

void definit_largeur_min(QWidget *w, int width)
{
    w->removeEventFilter(gardien());
    w->installEventFilter(gardien());
    retient(w, MIN_W, width);
}

void definit_largeur_max(QWidget *w, int width)
{
    retient(w, MAX_W, width);
}

void definit_taille_min(QWidget *w, QSize size)
{
    retient(w, MIN_SIZE, size);
}

void definit_taille_fixe(QWidget *w, QSize size)
{
    retient(w, FIXED_SIZE, size);
}

void definit_hauteur_fixe(QWidget *w, int height)
{
    retient(w, FIXED_H, height);
}

void definit_taille_icone(QAbstractButton *b, QSize size)
{
    retient(b, ICON_SIZE, size);
}

int largeur_min_base(const QWidget *w)
{
    return w->property(MIN_W).toInt();
}

void definit_police_relative(QWidget *w, double factor, QFont::Weight weight)
{
    w->setProperty(FONT_WEIGHT, static_cast<int>(weight));
    retient(w, FONT_FACTOR, factor);
}

void reechelonne()
{
    for (QWidget *w : QApplication::allWidgets())
        applique(w);
}

} // namespace theme
