// Suivi par apparence et continuité du mouvement, en coordonnées de l'image vidéo.
#pragma once

#include <QImage>
#include <QPointF>

#include <array>
#include <memory>
#include <optional>
#include <span>

namespace detect {

/// Les objets d'une même image partagent ses pixels et ses réductions, calculées à la demande.
class Image {
public:
    explicit Image(const QImage &image);

private:
    friend class Piste;
    const QImage &niveau(int facteur);
    std::array<QImage, 3> m_niveaux;
};

struct Observation {
    std::optional<QPoint> coin;
    bool a_verifier = false;
    bool croisement = false;
};

struct Motif;
struct TrameFiable;
class Piste {
public:
    Piste(const QImage &motif, std::optional<QPoint> coin, double date);
    QSize taille() const;
    std::optional<QPoint> dernier_coin() const { return m_dernier; }
    Observation recherche(Image &image, double date) const;
    /// Appelé après comparaison avec les autres mobiles. Seule une observation sûre actualise la vitesse.
    void enregistre(Observation observation, double date, const Image &trame);

private:
    Observation cherche_motif(Image &image, double date, QRect limites, const TrameFiable &reference) const;
    struct Mesure {
        QPoint coin;
        double date;
    };
    // Contrôle de continuité distinct de la prédiction fondée sur les seules positions fiables.
    std::optional<Mesure> m_avant, m_recente;
    QImage m_trame_fiable;
    std::shared_ptr<const Motif> m_motif;
    std::optional<QPoint> m_dernier;
    QPointF m_vitesse;
    double m_date, m_intervalle = 0;
    int m_manques = 0;
};

/// Recherche ponctuelle d'un motif, avec ou sans position de départ.
std::optional<QPoint> localise_motif(const QImage &motif, const QImage &image, std::optional<QPoint> coin,
                                     bool *douteux = nullptr);
struct ExempleDetail;
using ReferenceDetail = std::shared_ptr<const ExempleDetail>;
/// Conserve le détail pointé et son voisinage sur une image de référence.
ReferenceDetail prepare_detail(const QImage &image, QPointF point);
/// Les exemples vont du plus ancien au plus récent. La recherche porte sur le voisinage de la dernière mesure.
std::optional<QPointF> retrouve_detail(std::span<const ReferenceDetail> exemples, const QImage &image, QPointF derniere);
/// Cas d'un seul pointage sur la trame précédente.
std::optional<QPointF> retrouve_detail(const QImage &precedente, const QImage &suivante, QPointF point);
/// Pointage assisté d'un mobile flou ou sans détail net : ce qui a bougé depuis les images précédentes `avant`
/// et qui a la couleur du mobile. La couleur vient des pixels qui ont bougé près d'un point déjà pointé.
using Couleur = std::array<double, 3>;
std::optional<Couleur> couleur_mobile(const QImage &image, std::span<const QImage> avant, QPointF point);
/// Recherche autour de la position prévue. Sans vitesse connue, toute la zone compte autant.
std::optional<QPointF> cherche_mobile(const QImage &image, std::span<const QImage> avant, QPointF prevision, double rayon,
                                      const Couleur &couleur, bool vitesse_connue);
std::optional<QImage> decoupe(const QImage &image, int x, int y, int w, int h);
QImage reduit(const QImage &image, int facteur);
int facteur(const QImage &image, const QImage &motif);

} // namespace detect
