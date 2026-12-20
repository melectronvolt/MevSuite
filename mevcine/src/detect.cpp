#include "detect.h"

#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <tuple>
#include <vector>

namespace detect {

struct TrameFiable {
    const QImage &image;
    QRect cadre;
    bool consecutive; // aucun manque ni point incertain depuis cette image
};

namespace {

struct Sonde {
    int x, y, r, v, b;
};

Sonde sonde(const QImage &image, int x, int y)
{
    const uchar *p = image.constScanLine(y) + 3 * x;
    return {x, y, p[0], p[1], p[2]};
}

int luminosite(const Sonde &s) { return (s.r + 2 * s.v + s.b) / 4; }

/// Neuf paires de repères réparties sur l'objet pour le balayage, puis une grille plus dense pour le contrôle.
struct Patron {
    QImage image;
    std::array<Sonde, 18> reperes{};
    std::vector<Sonde> grille;
    std::array<double, 3> moyenne{};
    double variance = 0;

    explicit Patron(const QImage &source = {}, int limite_grille = 48) : image(source)
    {
        if (image.isNull())
            return;
        const int w = image.width(), h = image.height();
        const int sx = (w + limite_grille - 1) / limite_grille, sy = (h + limite_grille - 1) / limite_grille;
        for (int y = sy / 2; y < h; y += sy)
            for (int x = sx / 2; x < w; x += sx) {
                const Sonde s = sonde(image, x, y);
                grille.push_back(s);
                moyenne[0] += s.r;
                moyenne[1] += s.v;
                moyenne[2] += s.b;
                variance += s.r * s.r + s.v * s.v + s.b * s.b;
            }
        for (double &m : moyenne)
            m /= grille.size();
        variance = std::max(0.0, variance / grille.size() -
                                     std::inner_product(moyenne.begin(), moyenne.end(), moyenne.begin(), 0.0));
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                const int x0 = i * w / 3, y0 = j * h / 3;
                int meilleur = -1;
                Sonde &repere = reperes[j * 3 + i];
                Sonde &voisin = reperes[9 + j * 3 + i];
                repere = voisin = sonde(image, (2 * i + 1) * w / 6, (2 * j + 1) * h / 6);
                // Choisir un détail contrasté dans chaque case et conserver le centre si elle est unie.
                for (int y = y0; y < (j + 1) * h / 3; y += sy)
                    for (int x = x0; x < (i + 1) * w / 3; x += sx) {
                        const Sonde s = sonde(image, x, y);
                        const Sonde droite = sonde(image, std::min(x + sx, w - 1), y);
                        const Sonde bas = sonde(image, x, std::min(y + sy, h - 1));
                        const auto ecart = [&](const Sonde &v) {
                            return std::abs(v.r - s.r) + std::abs(v.v - s.v) + std::abs(v.b - s.b);
                        };
                        const int dx = ecart(droite), dy = ecart(bas);
                        const int contraste = std::max(dx, dy);
                        if (contraste > 0 && contraste > meilleur) {
                            meilleur = contraste;
                            repere = s;
                            voisin = dx >= dy ? droite : bas;
                        }
                    }
            }
    }
};

struct Candidat {
    QPoint coin;
    int cout = std::numeric_limits<int>::max();
    double distance = 0;
};

int cout_rapide(const uchar *origine, const std::array<qsizetype, 18> &decalages, const Patron &patron, int plafond)
{
    const Sonde &s = patron.reperes[4];
    const uchar *milieu = origine + decalages[4];
    const int lumiere = std::clamp((milieu[0] + 2 * milieu[1] + milieu[2]) / 4 - luminosite(s), -65, 65);
    int cout = 3 * std::abs(lumiere);
    for (size_t i = 0; i < decalages.size() && cout <= plafond; ++i) {
        const uchar *p = origine + decalages[i];
        const Sonde &ref = patron.reperes[i];
        cout += std::abs(p[0] - ref.r - lumiere) + std::abs(p[1] - ref.v - lumiere) + std::abs(p[2] - ref.b - lumiere);
    }
    return cout;
}

double distance(QPoint a, std::optional<QPoint> b)
{
    if (!b)
        return 0;
    const QPointF d = QPointF(a) - *b;
    return QPointF::dotProduct(d, d);
}

/// Un minimum par tuile, y compris lorsque deux objets identiques sont sur la même ligne.
std::vector<Candidat> minima(const Patron &patron, const QImage &image, QRect zone, std::optional<QPoint> prevision)
{
    const int tuile = std::clamp(std::min(patron.image.width(), patron.image.height()) / 3, 5, 24);
    std::array<qsizetype, 18> decalages;
    for (size_t i = 0; i < decalages.size(); ++i)
        decalages[i] = patron.reperes[i].y * image.bytesPerLine() + 3 * patron.reperes[i].x;
    const int nx = (zone.width() + tuile - 1) / tuile, ny = (zone.height() + tuile - 1) / tuile;
    std::vector<Candidat> resultats(nx * ny);
    const auto ligne = [&](int j) {
        for (int i = 0; i < nx; ++i) {
            Candidat &c = resultats[j * nx + i];
            const int gauche = zone.left() + i * tuile, haut = zone.top() + j * tuile;
            for (int y = haut; y <= std::min(haut + tuile - 1, zone.bottom()); ++y) {
                const uchar *p = image.constScanLine(y) + 3 * gauche;
                for (int x = gauche; x <= std::min(gauche + tuile - 1, zone.right()); ++x, p += 3) {
                    const int cout = cout_rapide(p, decalages, patron, c.cout);
                    if (cout <= c.cout) {
                        const double d = distance({x, y}, prevision);
                        if (cout < c.cout || d < c.distance)
                            c = {{x, y}, cout, d};
                    }
                }
            }
        }
    };
    if (qint64(zone.width()) * zone.height() < 40000) {
        for (int j = 0; j < ny; ++j)
            ligne(j);
    } else {
        std::vector<int> lignes(ny);
        std::iota(lignes.begin(), lignes.end(), 0);
        QtConcurrent::blockingMap(lignes, ligne);
    }
    std::sort(resultats.begin(), resultats.end(), [](const Candidat &a, const Candidat &b) {
        return std::tuple(a.cout, a.distance, a.coin.y(), a.coin.x()) <
               std::tuple(b.cout, b.distance, b.coin.y(), b.coin.x());
    });
    std::vector<Candidat> distincts;
    for (const Candidat &c : resultats) {
        if (std::none_of(distincts.begin(), distincts.end(),
                         [&](const Candidat &v) { return distance(c.coin, v.coin) < tuile * tuile; })) {
            distincts.push_back(c);
            if (distincts.size() == 8)
                break;
        }
    }
    return distincts;
}

struct Accord {
    QPoint coin;
    double cout;
    bool a_verifier;
};

/// Une forme unie doit aussi se détacher de ce qui l'entoure (une couleur de fond ne localise rien).
bool bord_visible(const QImage &image, QRect cadre, const std::array<double, 3> &couleur)
{
    const int d = std::max(2, std::min(cadre.width(), cadre.height()) / 4);
    const QRect tour = cadre.adjusted(-d, -d, d, d);
    std::array<int, 4> contrastes{};
    for (int i = 0; i < 5; ++i) {
        const int x = cadre.left() + i * (cadre.width() - 1) / 4;
        const int y = cadre.top() + i * (cadre.height() - 1) / 4;
        const std::array<QPoint, 4> bords = {QPoint(x, tour.top()), QPoint(x, tour.bottom()), QPoint(tour.left(), y),
                                             QPoint(tour.right(), y)};
        for (size_t k = 0; k < bords.size(); ++k) {
            if (!image.rect().contains(bords[k]))
                continue;
            const Sonde s = sonde(image, bords[k].x(), bords[k].y());
            if (std::max({std::abs(s.r - couleur[0]), std::abs(s.v - couleur[1]), std::abs(s.b - couleur[2])}) > 20)
                ++contrastes[k];
        }
    }
    return std::count_if(contrastes.begin(), contrastes.end(), [](int n) { return n >= 2; }) >= 2;
}

/// Corrélation centrée par canal et écart photométrique, évalués indépendamment de la prédiction.
std::optional<Accord> verifie(const Patron &patron, const QImage &image, QPoint coin)
{
    std::array<double, 3> somme{};
    double carres = 0, produit = 0, ecart = 0;
    for (const Sonde &a : patron.grille) {
        const Sonde b = sonde(image, coin.x() + a.x, coin.y() + a.y);
        somme[0] += b.r;
        somme[1] += b.v;
        somme[2] += b.b;
        carres += b.r * b.r + b.v * b.v + b.b * b.b;
        produit += a.r * b.r + a.v * b.v + a.b * b.b;
        const int dr = a.r - b.r, dv = a.v - b.v, db = a.b - b.b;
        ecart += dr * dr + dv * dv + db * db;
    }
    const double n = patron.grille.size();
    const double erreur = std::sqrt(ecart / (3 * n));
    for (double &s : somme)
        s /= n;
    if (patron.variance < 27) {
        if (erreur > 26 || !bord_visible(image, QRect(coin, patron.image.size()), somme))
            return {};
        return Accord{coin, erreur, erreur > 10};
    }
    const double variance = carres / n - std::inner_product(somme.begin(), somme.end(), somme.begin(), 0.0);
    if (variance < 3)
        return {};
    const double covariance = produit / n - std::inner_product(somme.begin(), somme.end(), patron.moyenne.begin(), 0.0);
    const double correlation = std::clamp(covariance / std::sqrt(patron.variance * variance), -1.0, 1.0);
    if (correlation < 0.59 || erreur > 95 || (erreur > 62 && correlation < 0.89))
        return {};
    return Accord{coin, 60 * (1 - correlation) + 0.16 * erreur, correlation < 0.88 || erreur > 32};
}

QRect positions(const QImage &image, const Patron &patron)
{
    return {0, 0, image.width() - patron.image.width() + 1, image.height() - patron.image.height() + 1};
}

QRect voisinage(QPoint centre, int rayon) { return QRect(centre - QPoint(rayon, rayon), centre + QPoint(rayon, rayon)); }

/// Sur un aplat, des contours de plusieurs côtés distinguent l'intérieur du mobile du fond à côté de lui.
bool detail_entoure(const QImage &motif, QPoint centre)
{
    const Sonde milieu = sonde(motif, centre.x(), centre.y());
    int directions = 0;
    for (const QPoint pas : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
        for (QPoint p = centre + pas; motif.rect().contains(p); p += pas) {
            const Sonde s = sonde(motif, p.x(), p.y());
            if (std::max({std::abs(s.r - milieu.r), std::abs(s.v - milieu.v), std::abs(s.b - milieu.b)}) >= 24) {
                ++directions;
                break;
            }
        }
    }
    return directions >= 3;
}

bool meme_detail(const QImage &reference, QRect cadre, const QImage &image, QPoint coin)
{
    const Patron detail(reference.copy(cadre));
    const auto accord = verifie(detail, image, coin);
    return accord && !accord->a_verifier;
}

// Un détail fixe peut ressembler au mobile, même si son éclairage varie un peu.
// Comparer les deux images au même endroit, hors du centre du dernier motif.
bool appartient_au_decor(const TrameFiable &reference, const Patron &motif, const QImage &image, const Accord &candidat)
{
    const QRect cadre(candidat.coin, motif.image.size());
    if (reference.image.size() != image.size() || reference.cadre.contains(cadre.center()))
        return false;
    const auto avant = verifie(motif, reference.image, candidat.coin);
    if (!avant)
        return false;
    return candidat.a_verifier || !avant->a_verifier || meme_detail(reference.image, cadre, image, candidat.coin);
}

Observation explore(const Patron &fin, const QImage &image, const Patron &petit, const QImage &reduite, int f, QRect zone,
                    std::optional<QPoint> prevision, bool vitesse_connue, const TrameFiable *reference = nullptr)
{
    if (zone.isEmpty())
        return {};
    const QRect petite = QRect(QPoint(zone.left() / f, zone.top() / f), QPoint(zone.right() / f, zone.bottom() / f))
                             .intersected(positions(reduite, petit));
    if (petite.isEmpty())
        return {};
    std::vector<Accord> accords;
    for (const Candidat &c : minima(petit, reduite, petite, prevision ? std::optional(*prevision / f) : std::nullopt)) {
        const QRect autour = voisinage(c.coin * f, f == 1 ? 1 : 2 * f).intersected(zone);
        std::optional<Accord> meilleur;
        for (int y = autour.top(); y <= autour.bottom(); ++y)
            for (int x = autour.left(); x <= autour.right(); ++x) {
                const auto a = verifie(fin, image, {x, y});
                if (a &&
                    (!meilleur || a->cout < meilleur->cout ||
                     (a->cout == meilleur->cout && distance(a->coin, prevision) < distance(meilleur->coin, prevision))))
                    meilleur = a;
            }
        if (!meilleur)
            continue;
        // Plusieurs positions peuvent avoir les mêmes couleurs aux repères. Recentrer chaque bassin
        // sur le minimum de la grille dense, jusqu’au pixel en pleine résolution.
        for (int pas = std::clamp(std::min(fin.image.width(), fin.image.height()) / 8, 2, 8);;
             pas = std::max(1, pas / 2)) {
            for (int tour = 0; tour < 4; ++tour) {
                const QPoint origine = meilleur->coin;
                for (int dy : {-pas, 0, pas})
                    for (int dx : {-pas, 0, pas}) {
                        const QPoint voisin = origine + QPoint(dx, dy);
                        if ((!dx && !dy) || !zone.contains(voisin))
                            continue;
                        const auto a = verifie(fin, image, voisin);
                        if (a && a->cout < meilleur->cout)
                            meilleur = a;
                    }
                if (origine == meilleur->coin)
                    break;
            }
            if (pas == 1)
                break;
        }
        if (!reference || !appartient_au_decor(*reference, fin, image, *meilleur))
            accords.push_back(*meilleur);
    }
    if (accords.empty())
        return {};
    const int cote = std::min(fin.image.width(), fin.image.height());
    const auto rang = [&](const Accord &a) {
        return a.cout + std::min(2.0, std::sqrt(distance(a.coin, prevision)) / std::max(3, cote / 2));
    };
    const auto &meilleur = *std::min_element(accords.begin(), accords.end(),
                                             [&](const Accord &a, const Accord &b) { return rang(a) < rang(b); });
    const int separation = std::max(3, cote / 3);
    const bool ambigu = std::any_of(accords.begin(), accords.end(), [&](const Accord &a) {
        if (distance(a.coin, meilleur.coin) < separation * separation || a.cout > meilleur.cout + 1.4)
            return false;
        // Deux apparences indiscernables : seule une trajectoire déjà établie peut les départager.
        return !vitesse_connue || std::sqrt(distance(a.coin, prevision)) <=
                                      std::sqrt(distance(meilleur.coin, prevision)) + std::max(4, cote / 2);
    });
    if (ambigu)
        return {meilleur.coin, true};
    // Un détail qui tourne ou change d'éclairage peut peu à peu s'écarter
    // du motif initial. La dernière image fiable peut confirmer le même détail
    // près de la prévision, uniquement sur deux images consécutives.
    if (meilleur.a_verifier && vitesse_connue && prevision && reference && reference->consecutive &&
        reference->image.rect().contains(reference->cadre)) {
        const double pas = std::sqrt(distance(reference->cadre.topLeft(), prevision));
        const double tolerance = std::min<double>(cote, 2 + 0.3 * pas);
        if (distance(meilleur.coin, prevision) <= tolerance * tolerance &&
            meme_detail(reference->image, reference->cadre, image, meilleur.coin))
            return {meilleur.coin, false};
    }
    return {meilleur.coin, meilleur.a_verifier};
}

} // namespace

struct Motif {
    std::array<Patron, 3> niveaux;
    explicit Motif(const QImage &image)
    {
        niveaux[0] = Patron(image.convertToFormat(QImage::Format_RGB888));
        for (int f : {2, 4})
            if (std::min(image.width(), image.height()) / f >= 12)
                niveaux[f / 2] = Patron(reduit(image, f));
    }
};

Image::Image(const QImage &source) { m_niveaux[0] = source.convertToFormat(QImage::Format_RGB888); }

const QImage &Image::niveau(int f)
{
    QImage &image = m_niveaux[f / 2];
    if (f > 1 && image.isNull())
        image = reduit(m_niveaux[0], f);
    return image;
}

Piste::Piste(const QImage &motif, std::optional<QPoint> coin, double date)
    : m_motif(std::make_shared<Motif>(motif)), m_dernier(coin), m_date(date)
{
    if (coin)
        m_recente = Mesure{*coin, date};
}

QSize Piste::taille() const { return m_motif->niveaux[0].image.size(); }

Observation Piste::recherche(Image &source, double date) const
{
    const QImage &image = source.niveau(1);
    const Patron &motif = m_motif->niveaux[0];
    const QRect limites = positions(image, motif);
    if (image.isNull() || motif.image.isNull() || limites.isEmpty())
        return {};
    const TrameFiable reference{m_trame_fiable, m_dernier ? QRect(*m_dernier, taille()) : QRect(), m_manques == 0};
    Observation resultat = cherche_motif(source, date, limites, reference);
    const int cote = std::min(taille().width(), taille().height());
    if (resultat.coin && m_recente && m_intervalle == 0) {
        // Avant de connaître la vitesse, un déplacement de plusieurs motifs
        // peut être un saut vers un autre mobile.
        const double rayon = std::max(64, 4 * cote);
        if (distance(*resultat.coin, m_dernier) > rayon * rayon)
            resultat.a_verifier = true;
    }
    if (!m_avant || !m_recente || date <= m_recente->date)
        return resultat;

    // Comparer les déplacements à durée égale, même si les images sont irrégulières.
    // Les points à vérifier servent au contrôle, sans modifier la prédiction fiable.
    const double rapport = (date - m_recente->date) / (m_recente->date - m_avant->date);
    const QPointF pas = QPointF(m_recente->coin - m_avant->coin) * rapport;
    const double longueur = std::hypot(pas.x(), pas.y());
    // Laisser de la place aux virages et aux erreurs de centrage des petits motifs.
    const double centrage = std::max(6, cote / 2);
    const double marge = centrage + 0.6 * longueur;

    // Si le centre sort du champ, une ressemblance ailleurs dans l'image ne
    // suffit plus. Seul un motif encore visible tout près du bord peut convenir.
    const QPointF centre = QPointF(m_recente->coin) + pas + QPointF(taille().width() / 2.0, taille().height() / 2.0);
    if (centre.x() < 0 || centre.x() >= image.width() || centre.y() < 0 || centre.y() >= image.height()) {
        if (!resultat.coin || distance(*resultat.coin, m_recente->coin + pas.toPoint()) > centrage * centrage)
            return {};
    }

    // Après quatre intervalles, le prolongement de la tangente devient peu fiable.
    // Ne jamais enregistrer la prévision elle-même en l'absence de motif visible.
    const auto pres_du_trajet = [&](double rayon) -> Observation {
        if (rapport > 4)
            return {};
        const QPoint attendu = m_recente->coin + pas.toPoint();
        const QRect zone = voisinage(attendu, static_cast<int>(std::ceil(rayon))).intersected(limites);
        const Observation proche = explore(motif, image, motif, image, 1, zone, attendu, false, &reference);
        if (proche.coin && distance(*proche.coin, attendu) <= rayon * rayon)
            return proche;
        return {};
    };

    // Après une perte ou une série de points incertains, un autre mobile peut
    // avoir une trajectoire régulière. Ne pas amorcer cette fausse piste par
    // un saut sans rapport avec la dernière vitesse fiable. Limiter l'extrapolation
    // après une longue interruption, même si les dates sont très espacées.
    if (resultat.coin && m_manques && m_intervalle > 0) {
        const double duree = std::min(date - m_recente->date, 4 * m_intervalle);
        const double rayon = cote + 2 * std::hypot(m_vitesse.x(), m_vitesse.y()) * duree;
        if (distance(*resultat.coin, m_recente->coin) > rayon * rayon) {
            const QPoint prevu = *m_dernier + (m_vitesse * std::min(date - m_date, 4 * m_intervalle)).toPoint();
            if (distance(*resultat.coin, prevu) > centrage * centrage)
                resultat = {};
        }
    }

    if (resultat.coin) {
        const QPointF saut = QPointF(*resultat.coin - m_recente->coin);
        const double erreur = std::hypot(saut.x() - pas.x(), saut.y() - pas.y());
        if (erreur <= marge) {
            // Après une occultation, la vitesse calculée sur les seules mesures
            // fiables peut dater. Préférer un accord net près du trajet récent.
            if (resultat.a_verifier && erreur > marge / 2) {
                const Observation proche = pres_du_trajet(marge / 2);
                if (proche.coin && !proche.a_verifier)
                    return {proche.coin, true};
            }
            return resultat;
        }
        // Une mesure douteuse intercalée ne doit pas faire rejeter le vrai mobile
        // lorsqu'il réapparaît à la position prévue par les deux points fiables.
        if (m_manques && !resultat.a_verifier && m_intervalle > 0 && date - m_date <= 4 * m_intervalle) {
            const QPoint prevu = *m_dernier + (m_vitesse * (date - m_date)).toPoint();
            if (distance(*resultat.coin, prevu) <= centrage * centrage)
                return resultat;
        }
        // Un rebond peut inverser la vitesse. Conserver la proposition pour examen
        // tant que la distance parcourue reste plausible.
        // En début de film, deux images identiques peuvent précéder le premier mouvement.
        const double limite = longueur == 0 && !m_manques ? std::max(3.0 * cote, 2 * marge) : longueur + 2 * marge;
        if (!resultat.a_verifier && std::hypot(saut.x(), saut.y()) <= limite)
            return {resultat.coin, true};
    }

    const Observation proche = pres_du_trajet(marge);
    return {proche.coin, proche.coin.has_value()};
}

Observation Piste::cherche_motif(Image &source, double date, QRect limites, const TrameFiable &reference) const
{
    const QImage &image = source.niveau(1);
    const Patron &motif = m_motif->niveaux[0];
    std::optional<QPoint> prevision = m_dernier;
    if (prevision && m_intervalle > 0 && date > m_date)
        *prevision += (m_vitesse * std::min(date - m_date, 4 * m_intervalle)).toPoint();
    Observation locale;
    if (prevision) {
        const int base = std::clamp(std::min(taille().width(), taille().height()) / 2, 16, 60);
        const QRect zone = voisinage(*prevision, base * (1 + std::min(m_manques, 2))).intersected(limites);
        locale = explore(motif, image, motif, image, 1, zone, prevision, m_intervalle > 0 && m_manques < 3, &reference);
        if (zone == limites)
            return locale;
        if (locale.coin && !locale.a_verifier && zone.contains(voisinage(*locale.coin, 2).intersected(limites)))
            return locale;
    }
    const int f = facteur(image, motif.image);
    const Observation globale = explore(motif, image, m_motif->niveaux[f / 2], source.niveau(f), f, limites, prevision,
                                        m_intervalle > 0 && m_manques < 3, &reference);
    return globale.coin ? globale : locale;
}

void Piste::enregistre(Observation o, double date, const Image &trame)
{
    if (o.coin && (!m_recente || date > m_recente->date)) {
        m_avant = m_recente;
        m_recente = Mesure{*o.coin, date};
    }
    if (!o.coin || o.a_verifier) {
        // Après un croisement, chaque mobile peut occuper l'ancienne place de
        // l'autre. Garder la vitesse, mais ne pas confondre l'autre avec le fond.
        if (o.croisement)
            m_trame_fiable = {};
        m_manques = std::min(m_manques + 1, 3);
        return;
    }
    if (m_dernier && date > m_date) {
        m_intervalle = date - m_date;
        m_vitesse = (QPointF(*o.coin) - *m_dernier) / m_intervalle;
    }
    m_trame_fiable = trame.m_niveaux[0]; // QImage partage les pixels entre les pistes
    m_dernier = o.coin;
    m_date = date;
    m_manques = 0;
}

std::optional<QPoint> localise_motif(const QImage &motif, const QImage &image, std::optional<QPoint> coin, bool *douteux)
{
    // Écarter les dimensions impossibles avant de lire les pixels du motif.
    if (motif.isNull() || motif.width() > image.width() || motif.height() > image.height()) {
        if (douteux)
            *douteux = false;
        return std::nullopt;
    }
    Image trame(image);
    const Observation o = Piste(motif, coin, 0).recherche(trame, 1);
    if (douteux)
        *douteux = o.a_verifier;
    return o.coin;
}

struct ExempleDetail {
    QSize dimensions;
    QPointF decalage; // du coin du motif jusqu'au point exact de l'élève
    Patron patron;
    QImage contexte;
    QPoint coin_source; // dans le contexte, pour le contrôle en sens inverse
    int rayon;
};

namespace {

bool dans_image(const QImage &image, QPointF p)
{
    return p.x() >= 0 && p.y() >= 0 && p.x() < image.width() && p.y() < image.height();
}

// Ajustement local par les gradients des deux images. Chaque canal peut changer de luminosité.
QPointF decalage_fin(const Patron &patron, const QImage &image, QPoint coin)
{
    const QImage &motif = patron.image;
    double xx = 0, xy = 0, yy = 0, xr = 0, yr = 0;
    std::array<double, 3> somme_x{}, somme_y{}, somme_r{};
    int n = 0;
    for (const Sonde &s : patron.grille) {
        if (s.x < 1 || s.y < 1 || s.x + 1 >= motif.width() || s.y + 1 >= motif.height())
            continue;
        const uchar *a = motif.constScanLine(s.y) + 3 * s.x;
        const uchar *b = image.constScanLine(coin.y() + s.y) + 3 * (coin.x() + s.x);
        const auto pa = motif.bytesPerLine(), pb = image.bytesPerLine();
        for (int c = 0; c < 3; ++c) {
            const double gx = (a[c + 3] - a[c - 3] + b[c + 3] - b[c - 3]) * 0.25;
            const double gy = (a[c + pa] - a[c - pa] + b[c + pb] - b[c - pb]) * 0.25;
            const double r = a[c] - b[c];
            xx += gx * gx;
            xy += gx * gy;
            yy += gy * gy;
            xr += gx * r;
            yr += gy * r;
            somme_x[c] += gx;
            somme_y[c] += gy;
            somme_r[c] += r;
        }
        ++n;
    }
    if (!n)
        return {};
    for (int c = 0; c < 3; ++c) {
        xx -= somme_x[c] * somme_x[c] / n;
        xy -= somme_x[c] * somme_y[c] / n;
        yy -= somme_y[c] * somme_y[c] / n;
        xr -= somme_x[c] * somme_r[c] / n;
        yr -= somme_y[c] * somme_r[c] / n;
    }
    const double det = xx * yy - xy * xy;
    // Un bord rectiligne ne renseigne pas le déplacement dans les deux directions.
    if (det <= 1e-5 * (xx + yy) * (xx + yy))
        return {};
    const QPointF pas((yy * xr - xy * yr) / det, (xx * yr - xy * xr) / det);
    return std::abs(pas.x()) <= 0.75 && std::abs(pas.y()) <= 0.75 ? pas : QPointF();
}

std::optional<QPointF> recherche_exemple(const ExempleDetail &exemple, const QImage &image, QPointF derniere)
{
    if (image.size() != exemple.dimensions)
        return {};
    const Patron &patron = exemple.patron;
    const QPoint attendu = (derniere - exemple.decalage).toPoint();
    const int r = exemple.rayon;
    const QRect voisin = QRect(attendu, patron.image.size()).adjusted(-r, -r, r, r).intersected(image.rect());
    const QImage extrait = image.copy(voisin).convertToFormat(QImage::Format_RGB888);
    const auto accord = explore(patron, extrait, patron, extrait, 1, positions(extrait, patron), attendu - voisin.topLeft(), false);
    if (!accord.coin || accord.a_verifier)
        return {};

    const Patron retour(extrait.copy(QRect(*accord.coin, patron.image.size())),
                        std::max(patron.image.width(), patron.image.height()));
    const QImage &avant = exemple.contexte;
    const auto inverse = explore(retour, avant, retour, avant, 1, positions(avant, retour), exemple.coin_source, false);
    if (!inverse.coin || inverse.a_verifier || distance(*inverse.coin, exemple.coin_source) > 4)
        return {};
    return QPointF(voisin.topLeft() + *accord.coin) + exemple.decalage + decalage_fin(patron, extrait, *accord.coin);
}

} // namespace

ReferenceDetail prepare_detail(const QImage &source, QPointF point)
{
    if (!dans_image(source, point))
        return {};
    const QPoint pixel(static_cast<int>(point.x()), static_cast<int>(point.y()));
    // Un petit motif préserve le détail choisi. On l'élargit sur une zone unie, par exemple au centre d'une bille.
    for (int rayon : {8, 16, 28}) {
        const QRect cadre = voisinage(pixel, rayon).intersected(source.rect());
        // Tous les pixels du détail comptent, y compris le dernier pixel du contour d'un mobile uni.
        Patron patron(source.copy(cadre).convertToFormat(QImage::Format_RGB888), 2 * rayon + 1);
        if (patron.variance < 100 || (rayon != 8 && !detail_entoure(patron.image, pixel - cadre.topLeft())))
            continue;
        const int r = std::clamp(std::min(source.width(), source.height()) / 10, 40, 96);
        const QRect voisin = cadre.adjusted(-r, -r, r, r).intersected(source.rect());
        return std::make_shared<ExempleDetail>(source.size(), point - cadre.topLeft(), std::move(patron),
            source.copy(voisin).convertToFormat(QImage::Format_RGB888), cadre.topLeft() - voisin.topLeft(), r);
    }
    return {};
}

std::optional<QPointF> retrouve_detail(std::span<const ReferenceDetail> exemples, const QImage &image, QPointF derniere)
{
    if (!dans_image(image, derniere))
        return {};
    std::vector<QPointF> accords;
    for (const auto &exemple : exemples) {
        if (!exemple)
            continue;
        const auto p = recherche_exemple(*exemple, image, derniere);
        if (!p || !dans_image(image, *p))
            continue;
        // Toutes les propositions reconnues doivent désigner le même détail à trois pixels près.
        if (std::any_of(accords.begin(), accords.end(), [&](QPointF q) {
                return QPointF::dotProduct(q - *p, q - *p) > 9.0;
            }))
            return {};
        accords.push_back(*p);
    }
    // Le dernier pointage explicite a priorité quand les exemples concordent.
    return accords.empty() ? std::nullopt : std::optional(accords.back());
}

std::optional<QPointF> retrouve_detail(const QImage &precedente, const QImage &suivante, QPointF point)
{
    const std::array exemples{prepare_detail(precedente, point)};
    return retrouve_detail(exemples, suivante, point);
}

QImage reduit(const QImage &image, int f)
{
    const QImage source = image.convertToFormat(QImage::Format_RGB888);
    if (f <= 1 || source.isNull())
        return source;
    const QSize taille(source.width() / f, source.height() / f);
    if (taille.isEmpty())
        return {};
    QImage sortie(taille, QImage::Format_RGB888);
    for (int y = 0; y < taille.height(); ++y) {
        uchar *dest = sortie.scanLine(y);
        for (int x = 0; x < taille.width(); ++x, dest += 3) {
            std::array<qint64, 3> somme{};
            for (int dy = 0; dy < f; ++dy) {
                const uchar *p = source.constScanLine(y * f + dy) + 3 * x * f;
                for (int dx = 0; dx < f; ++dx, p += 3)
                    for (int c = 0; c < 3; ++c)
                        somme[c] += p[c];
            }
            for (int c = 0; c < 3; ++c)
                dest[c] = static_cast<uchar>(somme[c] / (qint64(f) * f));
        }
    }
    return sortie;
}

int facteur(const QImage &image, const QImage &motif)
{
    int f = 1;
    while (f < 4 && std::max(image.width(), image.height()) / (2 * f) >= 640 &&
           std::min(motif.width(), motif.height()) / (2 * f) >= 12)
        f *= 2;
    return f;
}

namespace {

// Pour chaque pixel de la zone, l'écart de couleur avec les images précédentes. Le plus petit des écarts
// efface la trace que le mobile a laissée à sa place d'avant sur chacune d'elles.
std::vector<float> mouvement(const QImage &ici, std::span<const QImage> avant, QSize taille, QRect zone)
{
    std::vector<QImage> autres;
    for (const QImage &a : avant)
        if (a.size() == taille)
            autres.push_back(a.copy(zone).convertToFormat(QImage::Format_RGB888));
    const int w = zone.width();
    std::vector<float> ecarts(static_cast<size_t>(w) * zone.height(), 0.0f);
    if (autres.empty())
        return ecarts;
    for (int y = 0; y < zone.height(); ++y) {
        const uchar *p = ici.constScanLine(y);
        for (int x = 0; x < w; ++x, p += 3) {
            int plus_petit = std::numeric_limits<int>::max();
            for (const QImage &a : autres) {
                const uchar *q = a.constScanLine(y) + 3 * x;
                plus_petit = std::min(plus_petit, std::abs(p[0] - q[0]) + std::abs(p[1] - q[1]) + std::abs(p[2] - q[2]));
            }
            ecarts[static_cast<size_t>(y) * w + x] = static_cast<float>(plus_petit);
        }
    }
    return ecarts;
}

// En dessous, rien n'a vraiment bougé (somme des écarts des trois canaux).
constexpr float MOUVEMENT_NET = 30.0f;
// Tolérance sur la couleur du mobile, que le flou du mouvement mélange au fond.
constexpr double ECART_COULEUR = 45.0;
// Force minimale de la meilleure réponse, en moyenne sur 5 × 5 pixels.
constexpr double FORCE_MINIMALE = 20.0;
// La tache du mobile : écart de couleur maximal, au carré et en multiple de ECART_COULEUR², et demi-côté
// maximal en pixels. 1,4 ECART_COULEUR² donne la même limite que la ressemblance exp(−d²/2σ²) ≥ 0,5.
constexpr double SEUIL_TACHE = 1.4;
constexpr int TACHE_MAX = 30;

} // namespace

std::optional<Couleur> couleur_mobile(const QImage &image, std::span<const QImage> avant, QPointF point)
{
    if (!dans_image(image, point))
        return {};
    const QPoint centre(static_cast<int>(point.x()), static_cast<int>(point.y()));
    const QRect zone = voisinage(centre, 4).intersected(image.rect());
    const QImage ici = image.copy(zone).convertToFormat(QImage::Format_RGB888);
    const auto ecarts = mouvement(ici, avant, image.size(), zone);
    const float plus = *std::ranges::max_element(ecarts);
    Couleur somme{};
    double total = 0;
    for (int y = 0; y < zone.height(); ++y) {
        const uchar *p = ici.constScanLine(y);
        for (int x = 0; x < zone.width(); ++x, p += 3) {
            const float e = ecarts[static_cast<size_t>(y) * zone.width() + x];
            // Les pixels qui ont le plus bougé sont ceux du mobile. Sans mouvement net, le point pointé et ses voisins.
            const QPoint ecart = zone.topLeft() + QPoint(x, y) - centre;
            const double poids = plus >= MOUVEMENT_NET ? (e >= 0.5f * plus ? e : 0.0)
                                                       : (std::abs(ecart.x()) <= 1 && std::abs(ecart.y()) <= 1 ? 1.0 : 0.0);
            for (int c = 0; c < 3; ++c)
                somme[c] += poids * p[c];
            total += poids;
        }
    }
    if (total <= 0)
        return {};
    return Couleur{somme[0] / total, somme[1] / total, somme[2] / total};
}

std::optional<QPointF> cherche_mobile(const QImage &image, std::span<const QImage> avant, QPointF prevision, double rayon,
                                      const Couleur &couleur, bool vitesse_connue)
{
    if (!dans_image(image, prevision) || rayon <= 0)
        return {};
    const QPoint centre(static_cast<int>(prevision.x()), static_cast<int>(prevision.y()));
    const QRect zone = voisinage(centre, static_cast<int>(std::ceil(rayon)) + 3).intersected(image.rect());
    const int w = zone.width(), h = zone.height();
    const QImage ici = image.copy(zone).convertToFormat(QImage::Format_RGB888);
    const auto ecarts = mouvement(ici, avant, image.size(), zone);
    // le mouvement, pondéré par la ressemblance avec la couleur du mobile
    std::vector<double> reponse(ecarts.size());
    for (int y = 0; y < h; ++y) {
        const uchar *p = ici.constScanLine(y);
        for (int x = 0; x < w; ++x, p += 3) {
            double d2 = 0;
            for (int c = 0; c < 3; ++c)
                d2 += (p[c] - couleur[c]) * (p[c] - couleur[c]);
            const size_t k = static_cast<size_t>(y) * w + x;
            reponse[k] = ecarts[k] * std::exp(-d2 / (2 * ECART_COULEUR * ECART_COULEUR));
        }
    }
    // moyenne sur 5 × 5 pixels, par une table des sommes cumulées
    std::vector<double> cumul(static_cast<size_t>(w + 1) * (h + 1), 0.0);
    const auto c = [&](int x, int y) -> double & { return cumul[static_cast<size_t>(y) * (w + 1) + x]; };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            c(x + 1, y + 1) = reponse[static_cast<size_t>(y) * w + x] + c(x, y + 1) + c(x + 1, y) - c(x, y);
    const double sigma = std::max(rayon / 2, 6.0);
    double meilleur = 0, force = 0;
    QPoint choix;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(x - 2, 0), x1 = std::min(x + 3, w), y0 = std::max(y - 2, 0), y1 = std::min(y + 3, h);
            const double moyenne = (c(x1, y1) - c(x0, y1) - c(x1, y0) + c(x0, y0)) / 25.0;
            double note = moyenne;
            if (vitesse_connue) {
                const double dx = zone.left() + x + 0.5 - prevision.x(), dy = zone.top() + y + 0.5 - prevision.y();
                note *= std::exp(-(dx * dx + dy * dy) / (2 * sigma * sigma));
            }
            if (note > meilleur) {
                meilleur = note;
                force = moyenne;
                choix = {x, y};
            }
        }
    }
    if (force < FORCE_MINIMALE)
        return {};
    // Le centre du mobile : seuls ses bords bougent nettement, mais toute sa surface a sa couleur. La tache est
    // l'ensemble des pixels de cette couleur reliés au meilleur pixel, à TACHE_MAX au plus. (La retracer avec sa
    // couleur moyenne la fait déborder sur un fond proche : essayé sur des lancers de balle filmés au lycée.)
    const auto ressemble = [&](QPoint q) {
        const uchar *p = ici.constScanLine(q.y()) + 3 * q.x();
        double d2 = 0;
        for (int k = 0; k < 3; ++k)
            d2 += (p[k] - couleur[k]) * (p[k] - couleur[k]);
        return d2 <= SEUIL_TACHE * ECART_COULEUR * ECART_COULEUR;
    };
    const auto tache = [&](QPoint depart) {
        std::vector<QPoint> pixels;
        if (!ressemble(depart))
            return pixels;
        std::vector<char> vu(static_cast<size_t>(w) * h, 0);
        vu[static_cast<size_t>(depart.y()) * w + depart.x()] = 1;
        pixels.push_back(depart);
        for (size_t i = 0; i < pixels.size(); ++i) {
            for (const QPoint pas : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
                const QPoint v = pixels[i] + pas;
                if (v.x() < 0 || v.y() < 0 || v.x() >= w || v.y() >= h || std::abs(v.x() - depart.x()) > TACHE_MAX ||
                    std::abs(v.y() - depart.y()) > TACHE_MAX)
                    continue;
                char &marque = vu[static_cast<size_t>(v.y()) * w + v.x()];
                if (!marque && ressemble(v)) {
                    marque = 1;
                    pixels.push_back(v);
                }
            }
        }
        return pixels;
    };
    // le meilleur pixel peut tomber sur le flou du bord : la tache part alors d'un voisin de la bonne couleur
    std::vector<QPoint> pixels;
    for (const QPoint q : {choix, choix + QPoint(1, 0), choix + QPoint(-1, 0), choix + QPoint(0, 1), choix + QPoint(0, -1)})
        if (QRect(0, 0, w, h).contains(q) && !(pixels = tache(q)).empty())
            break;
    if (pixels.empty())
        return {};
    double sx = 0, sy = 0;
    for (const QPoint q : pixels) {
        sx += q.x() + 0.5;
        sy += q.y() + 0.5;
    }
    return QPointF(zone.left() + sx / pixels.size(), zone.top() + sy / pixels.size());
}

std::optional<QImage> decoupe(const QImage &image, int x, int y, int w, int h)
{
    const QRect cadre = QRect(x, y, w, h).intersected(image.rect());
    if (cadre.isEmpty())
        return {};
    return image.copy(cadre).convertToFormat(QImage::Format_RGB888);
}

} // namespace detect
