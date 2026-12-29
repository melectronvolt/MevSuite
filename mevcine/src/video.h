// Lecture des images d'une vidéo, une par une.
//
// libavformat lit les pistes et leurs dates, libavcodec décode à la demande,
// libswscale fournit les pixels RVB. Les images déjà consultées restent en cache.
//
// Chaque trame distincte donne une image. Si les trames sont régulièrement espacées, la date de
// l'image n° i est (i - 1) / cadence_lecture. Si la cadence est variable (vidéos de
// téléphone, images perdues), les calculs utilisent sa date réelle
// (voir `InformationsVideo::instants`). Chaque trame décodée est identifiée par sa date, fournie par le décodeur.
//
// Les vidéos HDR des téléphones (HLG, PQ) sont décodées sur 16 bits, puis converties en couleurs
// ordinaires (SDR) par `ConversionHdr`.
//
// Seul le premier flux vidéo « véritable » est lu (spécificateur `V` de ffmpeg) : les miniatures et
// pochettes que certains fichiers rangent comme flux vidéo sont ignorées.

#pragma once

#include "hdr.h"

#include <QImage>
#include <QSize>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

struct InformationsVideo {
    /// images par seconde (cadence habituelle si elle est variable)
    double cadence_lecture = 25.0;
    /// Durée de lecture du flux vidéo, en secondes, dernière image comprise.
    double duree_lecture = 0.0;
    /// Durée du mouvement pour la cadence de prise de vue choisie par l'élève.
    double duree_a_la_cadence(double cadence) const;
    /// nombre d'images
    int nb_images = 0;
    /// dimensions des images décodées, sans rotation demandée par l'utilisateur
    int largeur = 0;
    int hauteur = 0;
    /// vrai si les trames ne sont pas régulièrement espacées dans le temps (images perdues, cadence
    /// qui change avec la lumière…), ce qui est signalé
    bool cadence_variable = false;
    /// vrai si les dates réelles des trames servent : cadence variable, ou presque régulière
    /// (téléphones : 40 puis 44 ms…). Chaque trame est alors une image, à sa date réelle.
    bool dates_reelles = false;
    /// cadence de prise de vue indiquée par le fichier, quand elle diffère de la cadence de lecture
    /// (vidéos au ralenti ou en accéléré des téléphones Android)
    std::optional<double> cadence_capture;
    /// cadence nominale notée par le téléphone (60 pour 59,94 images par seconde), quand elle est
    /// proche de la cadence de lecture : elle ne sert qu'à expliquer l'écart
    std::optional<double> cadence_nominale;
    /// fonction de transfert d'une vidéo HDR
    std::optional<Transfert> hdr;
    /// nom du codec selon FFmpeg (« h264 », « hevc »...)
    QString codec;
    /// dates de présentation des trames du flux, en seconde, dans l'ordre ; vide si le conteneur ne
    /// les donne pas (trames supposées régulières)
    std::vector<double> dates;
    /// date de la première trame décodée, en seconde
    double t0 = 0.0;

    /// La trame d'index `i` (à partir de 0), dans les limites des dates connues.
    int trame(int i) const;
    /// la trame (à partir de 0) dont la date est la plus proche de `t`
    int trame_de_date(double t) const;
    /// Avec les dates réelles, la date de chaque image depuis la première, comptée en intervalles
    /// habituels (1 / cadence_lecture) : 0 ; 1,02 ; 3,01... Sinon (images régulières), rien.
    std::optional<std::vector<double>> instants() const;
};

/// Si les trames ne sont pas régulièrement espacées (images perdues, cadence qui change avec la
/// lumière...), c'est-à-dire si un intervalle au moins s'écarte de l'intervalle médian, renvoie
/// l'intervalle habituel entre deux trames.
std::optional<double> cadence_variable(const std::vector<double> &dates);
/// Vrai si les dates des trames s'écartent d'une cadence régulière de plus que leurs arrondis :
/// 2 % d'un intervalle, plus la précision `pas` des dates du conteneur (sa base de temps, en
/// seconde ; une milliseconde pour les MKV et les WebM).
bool cadence_presque_reguliere(const std::vector<double> &dates, double pas);
/// nom lisible d'un codec, d'après le nom donné par FFmpeg
QString nom_codec(const QString &codec);
/// Ramène un nombre entier de quarts de tour dans [0, 360[. Un autre angle est refusé.
std::optional<int> rotation_video(qint64 degres);
/// applique une rotation dans le sens horaire (0, 90, 180 ou 270 degrés)
QImage tourne(const QImage &img, int rotation);

class LecteurVideo {
public:
    /// Lit les dates et décode la première image. L’ouverture peut être annulée depuis le fil graphique.
    static std::expected<std::unique_ptr<LecteurVideo>, QString> ouvre(const QString &chemin,
                                                                       const std::atomic_bool *annule = nullptr);
    ~LecteurVideo();
    LecteurVideo(const LecteurVideo &) = delete;
    LecteurVideo &operator=(const LecteurVideo &) = delete;

    InformationsVideo info;

    int rotation() const { return m_rotation; }
    void fixe_rotation(int rotation);
    /// dimensions des images, compte tenu de la rotation
    QSize dimensions() const;

    /// Récupère une image de la vidéo (numéro à partir de 1), tournée selon la rotation demandée.
    std::expected<QImage, QString> image(int index);
    /// Prépare une image dans un autre fil, pour qu'elle soit déjà en cache quand on la demandera. Pendant la
    /// lecture, la fenêtre dessine ainsi une image pendant que la suivante se décode. Sans effet si une
    /// préparation est déjà en cours ; une erreur sera signalée par `image`.
    void anticipe(int index);
    /// pour les tests : attend la fin de la préparation en cours
    void attend_anticipation() { m_fil.waitForDone(); }
    /// pour les tests : l'image est-elle déjà décodée ?
    bool en_cache(int index) const;

    /// pour les tests : oublie les images décodées et ferme le décodeur, pour un accès direct
    void oublie_cache_et_flux();
    /// pour les tests : lit une vidéo HDR sans la convertir
    void sans_conversion_hdr();

private:
    struct Flux;

    explicit LecteurVideo(const QString &chemin, InformationsVideo info);
    /// Les fonctions suivantes demandent que `m_verrou` soit pris.
    std::expected<QImage, QString> decode(int trame);
    void vide_cache();
    void met_en_cache(int trame, const QImage &img);
    QString m_chemin;
    /// rotation demandée : 0, 90, 180 ou 270 degrés dans le sens horaire
    int m_rotation = 0;
    /// conversion des images d'une vidéo HDR en SDR
    std::shared_ptr<const ConversionHdr> m_hdr;
    std::unique_ptr<Flux> m_flux;
    std::unordered_map<int, QImage> m_cache;
    std::deque<int> m_ordre_cache;
    qsizetype m_taille_cache = 0;
    /// Protège le décodeur et le cache, partagés par la fenêtre et le fil de préparation.
    mutable std::mutex m_verrou;
    std::atomic_bool m_anticipation = false;
    /// Un seul fil. Déclaré en dernier : il se termine avant la destruction du décodeur.
    QThreadPool m_fil;
};
