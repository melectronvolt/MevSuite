// Cadre tracé sur une image pour n'en garder qu'une zone : MeVPix recadre une photo, MeVCine
// découpe une vidéo. Le cadre est en pixels de l'image entière, le dessin en pixels de l'écran.
#pragma once

#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <algorithm>
#include <cmath>

namespace cadre_image {

/// Parties du cadre que l'on peut saisir. Un coin réunit deux bords.
enum Prise : int { Aucune = 0, Gauche = 1, Droite = 2, Haut = 4, Bas = 8, Deplace = 16, Nouveau = 32 };
/// Distance, en points d'écran, à laquelle un bord se saisit.
inline constexpr double PRISE_BORD = 8.0;
/// Côté minimal du cadre, en pixels de l'image.
inline constexpr double COTE_MIN = 8.0;

/// Partie du cadre sous le point `p`. `tolerance` est en pixels de l'image.
inline int prise_sous(const QRectF &cadre, QPointF p, double tolerance)
{
    int prise = Aucune;
    const bool face_y = p.y() >= cadre.top() - tolerance && p.y() <= cadre.bottom() + tolerance;
    const bool face_x = p.x() >= cadre.left() - tolerance && p.x() <= cadre.right() + tolerance;
    if (face_y && std::abs(p.x() - cadre.left()) <= tolerance)
        prise |= Gauche;
    else if (face_y && std::abs(p.x() - cadre.right()) <= tolerance)
        prise |= Droite;
    if (face_x && std::abs(p.y() - cadre.top()) <= tolerance)
        prise |= Haut;
    else if (face_x && std::abs(p.y() - cadre.bottom()) <= tolerance)
        prise |= Bas;
    if (!prise && cadre.contains(p))
        prise = Deplace;
    return prise;
}

inline Qt::CursorShape curseur(int prise)
{
    if (prise == (Gauche | Haut) || prise == (Droite | Bas))
        return Qt::SizeFDiagCursor;
    if (prise == (Gauche | Bas) || prise == (Droite | Haut))
        return Qt::SizeBDiagCursor;
    if (prise & (Gauche | Droite))
        return Qt::SizeHorCursor;
    if (prise & (Haut | Bas))
        return Qt::SizeVerCursor;
    if (prise == Deplace)
        return Qt::SizeAllCursor;
    return Qt::CrossCursor;
}

/// Cadre obtenu en glissant la souris de `origine` à `position`. Il ne sort jamais de l'image et
/// ses bords suivent des pixels entiers.
inline QRectF glisse(int prise, const QRectF &depart, QPointF origine, QPointF position, QSizeF image)
{
    const auto borne = [&](QPointF p) {
        return QPointF(std::clamp(p.x(), 0.0, image.width()), std::clamp(p.y(), 0.0, image.height()));
    };
    QRectF r = depart;
    if (prise == Nouveau) {
        r = QRectF(borne(origine), borne(position));
    } else if (prise == Deplace) {
        r.translate(position - origine);
        r.moveLeft(std::clamp(r.left(), 0.0, std::max(0.0, image.width() - r.width())));
        r.moveTop(std::clamp(r.top(), 0.0, std::max(0.0, image.height() - r.height())));
    } else {
        const QPointF p = borne(position);
        if (prise & Gauche)
            r.setLeft(p.x());
        if (prise & Droite)
            r.setRight(p.x());
        if (prise & Haut)
            r.setTop(p.y());
        if (prise & Bas)
            r.setBottom(p.y());
    }
    r = r.normalized().intersected(QRectF(QPointF(), image));
    return QRectF(QPointF(std::round(r.left()), std::round(r.top())),
                  QPointF(std::round(r.right()), std::round(r.bottom())));
}

inline bool assez_grand(const QRectF &cadre)
{
    return cadre.width() >= COTE_MIN && cadre.height() >= COTE_MIN;
}

/// Assombrit `image` autour du `cadre`, puis trace son contour et ses poignées (rectangles à l'écran).
inline void dessine(QPainter &p, const QRectF &image, const QRectF &cadre, double echelle = 1.0)
{
    QPainterPath ombre;
    ombre.setFillRule(Qt::OddEvenFill);
    ombre.addRect(image);
    ombre.addRect(cadre);
    p.fillPath(ombre, QColor(0, 0, 0, 140));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::black, 3.0 * echelle));
    p.drawRect(cadre);
    p.setPen(QPen(Qt::white, 1.5 * echelle, Qt::DashLine));
    p.drawRect(cadre);
    // Les coins et le milieu des bords.
    p.setPen(QPen(Qt::black, echelle));
    p.setBrush(Qt::white);
    const QPointF milieu = cadre.center(), demi(3.5 * echelle, 3.5 * echelle);
    for (const QPointF &q : {cadre.topLeft(), cadre.topRight(), cadre.bottomLeft(), cadre.bottomRight(),
                             QPointF(milieu.x(), cadre.top()), QPointF(milieu.x(), cadre.bottom()),
                             QPointF(cadre.left(), milieu.y()), QPointF(cadre.right(), milieu.y())})
        p.drawRect(QRectF(q - demi, q + demi));
}

} // namespace cadre_image
