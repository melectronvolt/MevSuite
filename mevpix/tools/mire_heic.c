// Fabrique tests/mire.heic, la photo HEIC de contrôle de MeVPix (--selftest-formats et tests).
//
// Comme une photo d'iPhone, l'image est une mosaïque de tuiles HEVC tournée par la propriété irot.
// Elle est enregistrée couchée (128 × 64 : une tuile rouge à gauche, une bleue à droite) et doit
// s'afficher debout (64 × 128 : rouge en haut, bleu en bas). Les tuiles mesurent 64 pixels de côté,
// la taille des blocs de x265 : plus petites, elles seraient complétées et la mosaïque fausse.
//
//   cc tools/mire_heic.c $(pkg-config --cflags --libs libheif) -o mire_heic && ./mire_heic tests/mire.heic
//
// Il faut une libheif avec un encodeur HEVC (x265).

#include <libheif/heif.h>

#include <stdio.h>

enum { COTE = 64 };

static int echec(const char *etape, struct heif_error err)
{
    fprintf(stderr, "%s : %s\n", etape, err.message);
    return 1;
}

static struct heif_image *tuile(unsigned char r, unsigned char g, unsigned char b)
{
    struct heif_image *image = NULL;
    if (heif_image_create(COTE, COTE, heif_colorspace_RGB, heif_chroma_interleaved_RGB, &image).code)
        return NULL;
    if (heif_image_add_plane(image, heif_channel_interleaved, COTE, COTE, 8).code)
        return NULL;
    size_t pas = 0;
    unsigned char *pixels = heif_image_get_plane2(image, heif_channel_interleaved, &pas);
    for (int y = 0; y < COTE; ++y) {
        for (int x = 0; x < COTE; ++x) {
            unsigned char *p = pixels + y * pas + 3 * x;
            p[0] = r;
            p[1] = g;
            p[2] = b;
        }
    }
    return image;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage : %s mire.heic\n", argv[0]);
        return 2;
    }
    heif_init(NULL);
    struct heif_context *ctx = heif_context_alloc();
    struct heif_encoder *encodeur = NULL;
    struct heif_error err = heif_context_get_encoder_for_format(ctx, heif_compression_HEVC, &encodeur);
    if (err.code)
        return echec("encodeur HEVC", err);
    heif_encoder_set_lossy_quality(encodeur, 90);

    struct heif_image *tuiles[2] = {tuile(255, 0, 0), tuile(0, 0, 255)};
    if (!tuiles[0] || !tuiles[1]) {
        fprintf(stderr, "tuiles : mémoire insuffisante\n");
        return 1;
    }
    struct heif_encoding_options *options = heif_encoding_options_alloc();
    options->image_orientation = heif_orientation_rotate_90_cw;
    struct heif_image_handle *mosaique = NULL;
    err = heif_context_add_grid_image(ctx, 2 * COTE, COTE, 2, 1, options, &mosaique);
    if (err.code)
        return echec("mosaïque", err);
    for (unsigned colonne = 0; colonne < 2; ++colonne) {
        err = heif_context_add_image_tile(ctx, mosaique, colonne, 0, tuiles[colonne], encodeur);
        if (err.code)
            return echec("tuile", err);
    }
    heif_context_set_primary_image(ctx, mosaique);
    err = heif_context_write_to_file(ctx, argv[1]);
    if (err.code)
        return echec("écriture", err);

    heif_image_handle_release(mosaique);
    heif_encoding_options_free(options);
    heif_image_release(tuiles[0]);
    heif_image_release(tuiles[1]);
    heif_encoder_release(encodeur);
    heif_context_free(ctx);
    heif_deinit();
    return 0;
}
