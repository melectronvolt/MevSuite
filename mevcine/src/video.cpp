#include "video.h"

#include "i18n.h"

#include <QDeadlineTimer>
#include <QFileInfo>
#include <QScopeGuard>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype CACHE_MAX = qsizetype(512) * 1024 * 1024;
constexpr int SAUT_MAX = 25;
constexpr double TOLERANCE_CADENCE = 0.25;
/// écart relatif en deçà duquel la cadence annoncée par le fichier remplace la cadence mesurée
constexpr double ECART_CADENCE_ANNONCEE = 0.005;
constexpr int ATTENTE_MAX = 120000;
constexpr int ATTENTE_IMAGE = 60000;

QString erreur_av(int code)
{
    char message[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(code, message, sizeof(message));
    return trad("Erreur de lecture vidéo : {}", QString::fromUtf8(message));
}

/// Le pointeur transmis à FFmpeg reste stable pendant toute la vie du conteneur.
struct Fichier {
    AVFormatContext *format = avformat_alloc_context();
    AVPacket *paquet = av_packet_alloc();
    AVStream *piste = nullptr;
    const std::atomic_bool *annule = nullptr;
    QDeadlineTimer limite;

    Fichier() = default;
    Fichier(const Fichier &) = delete;
    Fichier &operator=(const Fichier &) = delete;
    ~Fichier()
    {
        av_packet_free(&paquet);
        avformat_close_input(&format);
    }

    bool interrompu() const { return (annule && annule->load()) || limite.hasExpired(); }

    std::expected<void, QString> ouvre(const QString &chemin)
    {
        if (!format || !paquet)
            return std::unexpected(erreur_av(AVERROR(ENOMEM)));
        format->interrupt_callback = {[](void *f) -> int { return static_cast<Fichier *>(f)->interrompu(); }, this};
        if (interrompu())
            return std::unexpected(erreur_av(AVERROR_EXIT));
        // Les fichiers locaux, y compris les lecteurs réseau Windows, sont lus via le protocole file.
        AVDictionary *options = nullptr;
        av_dict_set(&options, "protocol_whitelist", "file", 0);
        const QByteArray nom = QFileInfo(chemin).absoluteFilePath().toUtf8();
        int r = avformat_open_input(&format, nom.constData(), nullptr, &options);
        av_dict_free(&options);
        if (r >= 0)
            r = avformat_find_stream_info(format, nullptr);
        if (r < 0)
            return std::unexpected(erreur_av(r));
        for (unsigned i = 0; i < format->nb_streams; ++i) {
            AVStream *s = format->streams[i];
            if (avformat_match_stream_specifier(format, s, "V:0") > 0) {
                piste = s;
                return {};
            }
        }
        return std::unexpected(trad("ce fichier ne contient pas de vidéo"));
    }

    /// Ne pas écarter ici les paquets marqués DISCARD : le décodeur peut en avoir besoin.
    int suivant()
    {
        while (!interrompu()) {
            av_packet_unref(paquet);
            const int r = av_read_frame(format, paquet);
            if (r < 0)
                return r;
            if (paquet->stream_index == piste->index && paquet->size > 0)
                return 0;
        }
        return AVERROR_EXIT;
    }
};

/// Relever les dates des paquets sans décoder le film. Les images B arrivent parfois
/// après des images affichées plus tard : on classe les dates de présentation.
std::expected<InformationsVideo, QString> sonde(const QString &chemin, const std::atomic_bool *annule)
{
    Fichier f;
    f.annule = annule;
    f.limite.setRemainingTime(ATTENTE_MAX);
    if (auto r = f.ouvre(chemin); !r)
        return std::unexpected(r.error());
    const AVStream &s = *f.piste;
    const AVCodecParameters &codec = *s.codecpar;
    InformationsVideo info;
    info.codec = QString::fromLatin1(avcodec_get_name(codec.codec_id));
    if (codec.color_trc == AVCOL_TRC_ARIB_STD_B67)
        info.hdr = Transfert::Hlg;
    else if (codec.color_trc == AVCOL_TRC_SMPTE2084)
        info.hdr = Transfert::Pq;
    for (AVRational cadence : {s.avg_frame_rate, s.r_frame_rate}) {
        if (cadence.num > 0 && cadence.den > 0) {
            info.cadence_lecture = av_q2d(cadence);
            break;
        }
    }
    const double pas = av_q2d(s.time_base);
    if (!std::isfinite(pas) || pas <= 0)
        return std::unexpected(erreur_av(AVERROR_INVALIDDATA));
    const double duree_flux = s.duration > 0 ? s.duration * pas : 0.0;
    auto &dates = info.dates;
    double derniere_date = -std::numeric_limits<double>::infinity();
    std::optional<double> fin;
    bool dates_connues = true;
    qint64 compte = 0;
    int r;
    while ((r = f.suivant()) >= 0) {
        const AVPacket &p = *f.paquet;
        if (p.flags & AV_PKT_FLAG_DISCARD)
            continue;
        ++compte;
        if (p.pts == AV_NOPTS_VALUE)
            dates_connues = false;
        if (!dates_connues)
            continue;
        const double t = p.pts * pas;
        dates.push_back(t);
        if (t > derniere_date) {
            derniere_date = t;
            fin = p.duration > 0 ? std::optional(t + p.duration * pas) : std::nullopt;
        }
    }
    if (r != AVERROR_EOF)
        return std::unexpected(erreur_av(r));
    if (!dates_connues || (dates.size() == 1 && s.nb_frames > 1))
        dates.clear();
    std::sort(dates.begin(), dates.end());
    dates.erase(std::unique(dates.begin(), dates.end()), dates.end());
    const auto intervalle = cadence_variable(dates);
    info.cadence_variable = intervalle.has_value();
    // la cadence habituelle, et non la moyenne, faussée par les images perdues : c'est celle de la
    // caméra
    if (intervalle) {
        info.cadence_lecture = 1.0 / *intervalle;
    } else if (dates.size() > 1) {
        // La dernière image peut rester affichée longtemps et fausser la cadence moyenne du
        // fichier. Entre la première et la dernière trame, il y a exactement n - 1 intervalles.
        // On garde la cadence annoncée quand l'écart tient aux arrondis des horodatages.
        const double duree_mesuree = dates.back() - dates.front();
        const double intervalles = static_cast<double>(dates.size() - 1);
        const double duree_annoncee = intervalles / info.cadence_lecture;
        if (std::abs(duree_mesuree - duree_annoncee) > pas + 1e-6)
            info.cadence_lecture = intervalles / duree_mesuree;
    }
    // L'horloge d'un téléphone dérive un peu : 30,0134 images/s pour une vidéo annoncée à 30. À
    // moins d'un demi pour cent de la cadence annoncée, on garde le nombre rond, plus parlant.
    if (const AVRational annoncee = s.r_frame_rate; annoncee.num > 0 && annoncee.den > 0) {
        const double nominale = av_q2d(annoncee);
        if (nominale <= 1000.0 && std::abs(info.cadence_lecture / nominale - 1.0) < ECART_CADENCE_ANNONCEE)
            info.cadence_lecture = nominale;
    }
    // cadence presque régulière (téléphones : 40 puis 44 ms…) : les dates réelles des trames, plus
    // justes qu'une cadence moyenne
    info.dates_reelles = info.cadence_variable || cadence_presque_reguliere(dates, pas);
    const auto nombre = dates.size() > 1 ? static_cast<qint64>(dates.size()) : (s.nb_frames > 0 ? s.nb_frames : compte);
    if (nombre < 1 || nombre > std::numeric_limits<int>::max())
        return std::unexpected(trad("impossible de déterminer le nombre d'images"));
    info.nb_images = static_cast<int>(nombre);
    // Une piste audio plus longue ne doit pas rallonger la durée du mouvement.
    const double derniere = dates.empty() ? 0.0 : dates.back() - dates.front();
    if (duree_flux > derniere)
        info.duree_lecture = duree_flux;
    else if (fin && !dates.empty())
        info.duree_lecture = *fin - dates.front();
    else
        info.duree_lecture = dates.empty() ? nombre / info.cadence_lecture : derniere + 1.0 / info.cadence_lecture;
    if (const auto *capture = av_dict_get(f.format->metadata, "com.android.capture.fps", nullptr, 0)) {
        bool ok = false;
        const double c = QString::fromUtf8(capture->value).toDouble(&ok);
        if (ok && std::isfinite(c) && c > 0.0)
            (std::abs(c / info.cadence_lecture - 1.0) > 0.1 ? info.cadence_capture : info.cadence_nominale) = c;
    }
    return info;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// InformationsVideo
// ---------------------------------------------------------------------------------------------

double InformationsVideo::duree_a_la_cadence(double cadence) const
{
    return cadence > 0.0 ? duree_lecture * (cadence_lecture / cadence) : duree_lecture;
}

int InformationsVideo::trame(int i) const
{
    if (dates.empty())
        return i;
    return std::clamp(i, 0, static_cast<int>(dates.size()) - 1);
}

int InformationsVideo::trame_de_date(double t) const
{
    if (dates.empty()) {
        if (nb_images == 0)
            return 0;
        return static_cast<int>(std::clamp(std::round((t - t0) * cadence_lecture), 0.0, double(nb_images - 1)));
    }
    const int k = static_cast<int>(std::lower_bound(dates.begin(), dates.end(), t) - dates.begin());
    const int n = static_cast<int>(dates.size());
    if (k == 0)
        return 0;
    if (k == n || t - dates[k - 1] < dates[k] - t)
        return k - 1;
    return k;
}

std::optional<std::vector<double>> InformationsVideo::instants() const
{
    if (dates.size() < 2 || !dates_reelles)
        return std::nullopt;
    std::vector<double> res;
    res.reserve(dates.size());
    for (double d : dates)
        res.push_back((d - dates[0]) * cadence_lecture);
    return res;
}

// ---------------------------------------------------------------------------------------------
// fonctions de lecture
// ---------------------------------------------------------------------------------------------

std::optional<double> cadence_variable(const std::vector<double> &dates)
{
    if (dates.size() < 3)
        return std::nullopt;
    std::vector<double> ecarts;
    ecarts.reserve(dates.size() - 1);
    for (size_t k = 1; k < dates.size(); ++k)
        ecarts.push_back(dates[k] - dates[k - 1]);
    // Seule la valeur médiane est utile. Les écarts peuvent être réordonnés.
    const auto milieu = ecarts.begin() + ecarts.size() / 2;
    std::nth_element(ecarts.begin(), milieu, ecarts.end());
    const double mediane = *milieu;
    const auto habituel = [&](double ecart) { return std::abs(ecart - mediane) <= TOLERANCE_CADENCE * mediane; };
    if (mediane <= 0.0 || std::all_of(ecarts.begin(), ecarts.end(), habituel))
        return std::nullopt;
    // la moyenne des intervalles habituels, plus précise que la médiane
    double somme = 0.0;
    int n = 0;
    for (double e : ecarts) {
        if (habituel(e)) {
            somme += e;
            ++n;
        }
    }
    return somme / n;
}

bool cadence_presque_reguliere(const std::vector<double> &dates, double pas)
{
    const size_t n = dates.size();
    if (n < 3)
        return false;
    // droite des moindres carrés : date = moyenne + (k - k moyen) × intervalle
    const double k_moyen = (n - 1) / 2.0;
    double d_moyenne = 0.0;
    for (double d : dates)
        d_moyenne += d;
    d_moyenne /= double(n);
    double num = 0.0, den = 0.0;
    for (size_t k = 0; k < n; ++k) {
        num += (double(k) - k_moyen) * (dates[k] - d_moyenne);
        den += (double(k) - k_moyen) * (double(k) - k_moyen);
    }
    const double intervalle = num / den;
    if (!(intervalle > 0.0))
        return false;
    // les dates sont arrondies à la base de temps du conteneur
    const double seuil = 0.02 * intervalle + std::max(pas, 1e-6);
    for (size_t k = 0; k < n; ++k) {
        if (std::abs(dates[k] - (d_moyenne + (double(k) - k_moyen) * intervalle)) > seuil)
            return true;
    }
    return false;
}

QString nom_codec(const QString &codec)
{
    static const std::pair<QString, QString> NOMS[] = {
        {u"h264"_s, u"H.264 (AVC)"_s},  {u"hevc"_s, u"HEVC (H.265)"_s}, {u"av1"_s, u"AV1"_s},
        {u"vp8"_s, u"VP8"_s},           {u"vp9"_s, u"VP9"_s},           {u"prores"_s, u"Apple ProRes"_s},
        {u"apv"_s, u"APV (Samsung)"_s}, {u"mpeg2video"_s, u"MPEG-2"_s}, {u"mjpeg"_s, u"Motion JPEG"_s},
        {u"vvc"_s, u"VVC (H.266)"_s},
    };
    for (const auto &[c, nom] : NOMS) {
        if (c == codec)
            return nom;
    }
    if (codec == u"mpeg4")
        return trad("MPEG-4 partie 2");
    if (codec.isEmpty())
        return trad("inconnu");
    return codec.toUpper();
}

std::optional<int> rotation_video(qint64 degres)
{
    if (degres % 90 != 0)
        return std::nullopt;
    return static_cast<int>((degres % 360 + 360) % 360);
}

QImage tourne(const QImage &img, int degres)
{
    const auto angle = rotation_video(degres);
    if (!angle)
        return {};
    const int rotation = *angle;
    if (rotation == 0 || img.isNull())
        return img;
    const QImage src = img.format() == QImage::Format_RGB888 ? img : img.convertToFormat(QImage::Format_RGB888);
    const int w = src.width(), h = src.height();
    QImage out = rotation == 180 ? QImage(w, h, QImage::Format_RGB888) : QImage(h, w, QImage::Format_RGB888);
    if (src.isNull() || out.isNull())
        return {};
    // Un quart de tour écrit chaque ligne de la source dans une colonne. Parcourir l'image par petits carrés
    // garde les lignes de départ et d'arrivée dans le cache du processeur : une image 4K tourne cinq fois
    // plus vite que ligne par ligne.
    constexpr int COTE = 32;
    const uchar *depart = src.constBits();
    uchar *arrivee = out.bits();
    const qsizetype pas_depart = src.bytesPerLine(), pas_arrivee = out.bytesPerLine();
    const auto parcourt = [&](auto place) {
        for (int y0 = 0; y0 < h; y0 += COTE) {
            for (int x0 = 0; x0 < w; x0 += COTE) {
                for (int y = y0; y < std::min(y0 + COTE, h); ++y) {
                    const uchar *pixel = depart + y * pas_depart + 3 * x0;
                    for (int x = x0; x < std::min(x0 + COTE, w); ++x, pixel += 3) {
                        const auto [xo, yo] = place(x, y);
                        std::memcpy(arrivee + yo * pas_arrivee + 3 * xo, pixel, 3);
                    }
                }
            }
        }
    };
    using Place = std::pair<qsizetype, qsizetype>;
    switch (rotation) {
    case 90: parcourt([=](int x, int y) { return Place(h - 1 - y, x); }); break; // sens horaire
    case 180: parcourt([=](int x, int y) { return Place(w - 1 - x, h - 1 - y); }); break;
    case 270: parcourt([=](int x, int y) { return Place(y, w - 1 - x); }); break;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// LecteurVideo
// ---------------------------------------------------------------------------------------------

/// Un seul décodeur actif, sans lecture anticipée entre deux demandes d'image.
struct LecteurVideo::Flux {
    Fichier fichier;
    AVCodecContext *decodeur = nullptr;
    AVFrame *trame = av_frame_alloc();
    SwsContext *conversion = nullptr;
    int prochain = 0;
    bool fin = false;

    ~Flux()
    {
        sws_freeContext(conversion);
        av_frame_free(&trame);
        avcodec_free_context(&decodeur);
    }

    std::expected<void, QString> ouvre(const QString &chemin, const std::atomic_bool *annule)
    {
        fichier.annule = annule;
        fichier.limite.setRemainingTime(ATTENTE_IMAGE);
        if (auto r = fichier.ouvre(chemin); !r)
            return r;
        const AVCodecParameters *param = fichier.piste->codecpar;
        const AVCodec *codec = avcodec_find_decoder(param->codec_id);
        if (!codec)
            return std::unexpected(erreur_av(AVERROR_DECODER_NOT_FOUND));
        decodeur = avcodec_alloc_context3(codec);
        if (!decodeur || !trame)
            return std::unexpected(erreur_av(AVERROR(ENOMEM)));
        int r = avcodec_parameters_to_context(decodeur, param);
        if (r < 0)
            return std::unexpected(erreur_av(r));
        decodeur->pkt_timebase = fichier.piste->time_base;
        decodeur->thread_count = 2;
        r = avcodec_open2(decodeur, codec, nullptr);
        if (r < 0)
            return std::unexpected(erreur_av(r));
        return {};
    }

    /// Repartir d'une image clé avant la cible. Sans dates fiables, compter depuis le début.
    bool positionne(double date)
    {
        const auto *s = fichier.piste;
        const auto pts = std::llround(date / av_q2d(s->time_base));
        if (av_seek_frame(fichier.format, s->index, pts, AVSEEK_FLAG_BACKWARD) < 0)
            return false;
        avcodec_flush_buffers(decodeur);
        fin = false;
        return true;
    }

    /// À la fin du fichier, un paquet nul libère les dernières images B du décodeur.
    std::expected<void, QString> suivante()
    {
        while (!fichier.interrompu()) {
            int r = avcodec_receive_frame(decodeur, trame);
            if (r == 0)
                return {};
            if (r == AVERROR_EOF || fin)
                return std::unexpected(trad("fin du flux vidéo"));
            if (r != AVERROR(EAGAIN))
                return std::unexpected(erreur_av(r));
            r = fichier.suivant();
            fin = r == AVERROR_EOF;
            if (r < 0 && !fin)
                return std::unexpected(erreur_av(r));
            r = avcodec_send_packet(decodeur, fin ? nullptr : fichier.paquet);
            if (r < 0)
                return std::unexpected(erreur_av(r));
        }
        return std::unexpected(erreur_av(AVERROR_EXIT));
    }

    std::optional<double> date() const
    {
        if (trame->best_effort_timestamp == AV_NOPTS_VALUE)
            return std::nullopt;
        return trame->best_effort_timestamp * av_q2d(fichier.piste->time_base);
    }

    /// Les téléphones rangent la matrice d'affichage dans la piste ou dans la trame.
    QImage oriente(const QImage &image) const
    {
        const auto *param = fichier.piste->codecpar;
        const auto *mat = av_packet_side_data_get(param->coded_side_data, param->nb_coded_side_data,
                                                   AV_PKT_DATA_DISPLAYMATRIX);
        const auto *m = av_frame_get_side_data(trame, AV_FRAME_DATA_DISPLAYMATRIX);
        const uint8_t *donnees = m ? m->data : (mat ? mat->data : nullptr);
        const size_t taille = m ? m->size : (mat ? mat->size : 0);
        int32_t matrice[9];
        if (!donnees || taille < sizeof(matrice))
            return image;
        std::memcpy(matrice, donnees, sizeof(matrice));
        const bool miroir = double(matrice[0]) * matrice[4] < double(matrice[1]) * matrice[3];
        if (miroir)
            av_display_matrix_flip(matrice, 1, 0);
        const double angle = -av_display_rotation_get(matrice);
        if (!std::isfinite(angle))
            return image;
        const int degres = int(std::round(angle));
        QImage resultat = degres % 90 == 0 ? tourne(image, degres)
                                          : image.transformed(QTransform().rotate(angle));
        if (miroir)
            resultat = resultat.transformed(QTransform::fromScale(-1, 1));
        return resultat;
    }

    std::expected<QImage, QString> pixels(const ConversionHdr *hdr)
    {
        const int w = trame->width, h = trame->height;
        const AVPixelFormat sortie = hdr ? AV_PIX_FMT_RGB48 : AV_PIX_FMT_RGB24;
        const int taille = av_image_get_buffer_size(sortie, w, h, 1);
        if (taille <= 0)
            return std::unexpected(erreur_av(AVERROR_INVALIDDATA));
        conversion = sws_getCachedContext(conversion, w, h, AVPixelFormat(trame->format), w, h, sortie,
                                          SWS_BICUBIC, nullptr, nullptr, nullptr);
        if (!conversion)
            return std::unexpected(erreur_av(AVERROR(EINVAL)));
        const int *coeff = sws_getCoefficients(trame->colorspace);
        const bool complet = trame->color_range == AVCOL_RANGE_JPEG;
        sws_setColorspaceDetails(conversion, coeff, complet, coeff, 1, 0, 1 << 16, 1 << 16);

        // Alignement pour les conversions vectorisées, y compris en fin de dernière ligne.
        auto *tampon = static_cast<uint8_t *>(av_malloc(size_t(taille) + AV_INPUT_BUFFER_PADDING_SIZE));
        if (!tampon)
            return std::unexpected(erreur_av(AVERROR(ENOMEM)));
        const auto libere = qScopeGuard([tampon] { av_free(tampon); });
        uint8_t *plans[4] = {tampon};
        const int pas[4] = {taille / h};
        const int r = sws_scale(conversion, trame->data, trame->linesize, 0, h, plans, pas);
        if (r != h)
            return std::unexpected(erreur_av(r < 0 ? r : AVERROR_INVALIDDATA));
        QImage img;
        if (hdr)
            img = hdr->convertit(w, h, {reinterpret_cast<const uint16_t *>(tampon), size_t(taille) / 2});
        else
            img = QImage(tampon, w, h, pas[0], QImage::Format_RGB888).copy();
        img = oriente(img);
        if (img.isNull())
            return std::unexpected(trad("Mémoire insuffisante pour afficher cette image."));
        return img;
    }
};

LecteurVideo::LecteurVideo(const QString &chemin, InformationsVideo info_)
    : info(std::move(info_))
    , m_chemin(chemin)
{
    if (info.hdr)
        m_hdr = std::make_shared<ConversionHdr>(*info.hdr);
    m_fil.setMaxThreadCount(1);
}

LecteurVideo::~LecteurVideo()
{
    m_fil.waitForDone();
}

std::expected<std::unique_ptr<LecteurVideo>, QString> LecteurVideo::ouvre(const QString &chemin,
                                                                      const std::atomic_bool *annule)
{
    auto meta = sonde(chemin, annule);
    if (!meta)
        return std::unexpected(meta.error());
    std::unique_ptr<LecteurVideo> lecteur(new LecteurVideo(chemin, std::move(*meta)));
    // L'indicateur d'annulation n'est valide que pendant l'ouverture.
    Flux flux;
    if (auto r = flux.ouvre(chemin, annule); !r)
        return std::unexpected(r.error());
    if (auto r = flux.suivante(); !r)
        return std::unexpected(r.error());
    const auto premiere = flux.pixels(lecteur->m_hdr.get());
    if (!premiere)
        return std::unexpected(premiere.error());
    if (const auto t = flux.date()) {
        InformationsVideo &info = lecteur->info;
        // les dates des paquets doivent être celles des trames décodées ; sinon (B-frames
        // « empaquetées » des AVI...), on suppose les trames régulières à partir de la première
        if (!info.dates.empty() && std::abs(*t - info.dates[0]) > 0.5 / info.cadence_lecture) {
            info.dates.clear();
            info.cadence_variable = false;
            info.dates_reelles = false;
        }
        info.t0 = *t;
    }
    lecteur->info.largeur = premiere->width();
    lecteur->info.hauteur = premiere->height();
    lecteur->met_en_cache(0, *premiere);
    return lecteur;
}

void LecteurVideo::fixe_rotation(int degres)
{
    const auto angle = rotation_video(degres);
    const std::lock_guard verrou(m_verrou);
    if (angle && *angle != m_rotation) {
        m_rotation = *angle;
        vide_cache();
    }
}

QSize LecteurVideo::dimensions() const
{
    if (m_rotation % 180 == 90)
        return {info.hauteur, info.largeur};
    return {info.largeur, info.hauteur};
}

void LecteurVideo::vide_cache()
{
    m_cache.clear();
    m_ordre_cache.clear();
    m_taille_cache = 0;
}

void LecteurVideo::oublie_cache_et_flux()
{
    attend_anticipation(); // une image demandée avant l'appel ne doit pas revenir dans le cache après
    const std::lock_guard verrou(m_verrou);
    vide_cache();
    m_flux.reset();
}

void LecteurVideo::sans_conversion_hdr()
{
    const std::lock_guard verrou(m_verrou);
    m_hdr.reset();
}

void LecteurVideo::met_en_cache(int trame, const QImage &img)
{
    if (m_cache.contains(trame))
        return;
    m_taille_cache += img.sizeInBytes();
    m_cache.emplace(trame, img);
    m_ordre_cache.push_back(trame);
    while (m_taille_cache > CACHE_MAX && !m_ordre_cache.empty()) {
        const int vieux = m_ordre_cache.front();
        m_ordre_cache.pop_front();
        if (const auto it = m_cache.find(vieux); it != m_cache.end()) {
            m_taille_cache -= it->second.sizeInBytes();
            m_cache.erase(it);
        }
    }
}

std::expected<QImage, QString> LecteurVideo::image(int index)
{
    // le cache et le flux de ffmpeg sont indexés par trames
    const int i = info.trame(std::clamp(index, 1, info.nb_images) - 1);
    const std::lock_guard verrou(m_verrou);
    return decode(i);
}

bool LecteurVideo::en_cache(int index) const
{
    const int i = info.trame(std::clamp(index, 1, info.nb_images) - 1);
    const std::lock_guard verrou(m_verrou);
    return m_cache.contains(i);
}

void LecteurVideo::anticipe(int index)
{
    if (index < 1 || index > info.nb_images || m_anticipation.exchange(true))
        return;
    m_fil.start([this, i = info.trame(index - 1)] {
        try {
            const std::lock_guard verrou(m_verrou);
            (void)decode(i);
        } catch (const std::bad_alloc &) {
            // La mémoire manque : la demande directe de cette image le signalera.
        }
        m_anticipation = false;
    });
}

std::expected<QImage, QString> LecteurVideo::decode(int i)
{
    if (const auto it = m_cache.find(i); it != m_cache.end())
        return it->second;
    const bool saut = !m_flux || i < m_flux->prochain || i - m_flux->prochain > SAUT_MAX;
    // Si le conteneur ne sait pas revenir à une image clé, ou si la recherche saute
    // la cible, la lecture depuis le début reste exacte, même pour les AVI anciens.
    bool recherche = saut && i > 0 && i < static_cast<int>(info.dates.size());
    if (saut && !recherche)
        m_flux.reset();
    for (;;) {
        if (!m_flux) {
            auto flux = std::make_unique<Flux>();
            if (auto r = flux->ouvre(m_chemin, nullptr); !r)
                return std::unexpected(r.error());
            m_flux = std::move(flux);
        }
        Flux &flux = *m_flux;
        flux.fichier.limite.setRemainingTime(ATTENTE_IMAGE);
        if (recherche && !flux.positionne(info.dates[i - 1])) {
            m_flux.reset();
            recherche = false;
            continue;
        }
        while (true) {
            const auto r = flux.suivante();
            if (!r) {
                if (recherche && !flux.fichier.interrompu())
                    break;
                m_flux.reset();
                return std::unexpected(r.error());
            }
            const auto date = flux.date();
            if (recherche && !date)
                break;
            const int n = date && !info.dates.empty() ? info.trame_de_date(*date) : flux.prochain;
            if (n > i && recherche)
                break;
            flux.prochain = n + 1;
            if (n < i)
                continue;
            if (n > i) {
                m_flux.reset();
                return std::unexpected(trad("fin du flux vidéo"));
            }
            const auto brute = flux.pixels(m_hdr.get());
            if (!brute) {
                m_flux.reset();
                return std::unexpected(brute.error());
            }
            const QImage img = tourne(*brute, m_rotation);
            if (img.isNull())
                return std::unexpected(trad("Mémoire insuffisante pour afficher cette image."));
            met_en_cache(n, img);
            return img;
        }
        m_flux.reset();
        recherche = false;
    }
}
