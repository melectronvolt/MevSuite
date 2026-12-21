# shellcheck shell=bash
# Fonctions communes aux scripts d'empaquetage (à charger avec « source »).
#
# Variables facultatives : DIST (dossier des fichiers produits, dist/ par défaut), CACHE
# (téléchargements et dossiers intermédiaires, build-paquet/ par défaut).

RACINE=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
DIST=${DIST:-$RACINE/dist}
CACHE=${CACHE:-$RACINE/build-paquet}
mkdir -p "$DIST" "$CACHE"
DIST=$(cd "$DIST" && pwd)
CACHE=$(cd "$CACHE" && pwd)

# ffmpeg LGPL de BtbN (https://github.com/BtbN/FFmpeg-Builds) pour Linux et Windows. L'état est figé : deux
# fabrications de la même version contiennent le même ffmpeg. BtbN garde deux ans l'état du dernier jour de
# chaque mois et seulement deux semaines les autres. Pour en changer, reprendre ces quatre valeurs sur la page
# de l'état choisi (les empreintes sont dans son fichier checksums.sha256).
FFMPEG_URL=https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45
FFMPEG_VERSION=9.1
FFMPEG_ETAT=n9.1-7-gb19b76de55
declare -A FFMPEG_SHA256=(
    [linux64.tar.xz]=aa4a7da5ba80ffa819dd4eed785a40a5b3e28b513d72e48670208ec8f2afbbfc
    [win64.zip]=6a8af335105d39a89a4314b03d913e5e2d37a54301ba3c88e9d4a02b04fdced7
)

# libheif (photos HEIC de MeVPix), compilée avec son seul décodeur HEVC, libde265, pour Windows et l'AppImage
LIBHEIF_VERSION=1.23.7
LIBHEIF_SHA256=f7483e818503ea6224c8863e4a56ac02c7089021a98472c811c12aa19faf2475

# compile libheif dans $CACHE/libheif-<version> et l'installe dans $1 (lib ou bin, include) : décodage
# HEVC par libde265 (paquet de développement du système), sans encodeur, sans greffon chargé à
# l'exécution. Variable LIBHEIF : dossier des sources (et de COPYING).
compile_libheif() {
    local prefixe=$1 archive=$CACHE/libheif-$LIBHEIF_VERSION.tar.gz sans=() codec
    LIBHEIF=$CACHE/libheif-$LIBHEIF_VERSION
    telecharge "https://github.com/strukturag/libheif/releases/download/v$LIBHEIF_VERSION/libheif-$LIBHEIF_VERSION.tar.gz" \
        "$archive" "$LIBHEIF_SHA256"
    rm -rf "${LIBHEIF:?}"
    tar -xzf "$archive" -C "$CACHE"
    for codec in X265 X264 KVAZAAR UVG266 VVDEC VVENC OpenH264_DECODER DAV1D AOM_DECODER AOM_ENCODER SvtEnc \
        RAV1E JPEG_DECODER JPEG_ENCODER OpenJPEG_DECODER OpenJPEG_ENCODER FFMPEG_DECODER OPENJPH_ENCODER; do
        sans+=("-DWITH_$codec=OFF")
    done
    cmake -S "$LIBHEIF" -B "$LIBHEIF/compilation" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        "-DCMAKE_INSTALL_PREFIX=$prefixe" -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=ON \
        -DENABLE_PLUGIN_LOADING=OFF -DWITH_LIBDE265=ON -DWITH_LIBDE265_PLUGIN=OFF "${sans[@]}" \
        -DWITH_UNCOMPRESSED_CODEC=OFF -DWITH_LIBSHARPYUV=OFF -DWITH_EXAMPLES=OFF -DWITH_GDK_PIXBUF=OFF \
        -DBUILD_TESTING=OFF -DBUILD_DOCUMENTATION=OFF
    cmake --build "$LIBHEIF/compilation"
    cmake --install "$LIBHEIF/compilation" --strip
}

# nom affiché du logiciel $1 (mevpix → MeVPix)
nom_affiche() {
    case $1 in
        mevpix) echo MeVPix ;;
        mevcine) echo MeVCine ;;
        mevreg) echo MeVReg ;;
        mevsono) echo MeVSono ;;
        *) echo "logiciel inconnu : $1" >&2; return 1 ;;
    esac
}

# version du logiciel $1, lue dans son CMakeLists.txt (project(… VERSION x.y.z))
version_de() {
    grep -oE 'VERSION [0-9]+\.[0-9]+\.[0-9]+' "$RACINE/$1/CMakeLists.txt" | head -n 1 | cut -d' ' -f2
}

# télécharge $1 dans $2 et vérifie son empreinte SHA-256 $3
telecharge() {
    local url=$1 fichier=$2 empreinte=$3
    if [ ! -f "$fichier" ] || ! echo "$empreinte  $fichier" | sha256sum -c --quiet - 2>/dev/null; then
        mkdir -p "$(dirname "$fichier")"
        curl -fsSL --retry 3 -o "$fichier.part" "$url" || return 1
        echo "$empreinte  $fichier.part" | sha256sum -c --quiet - \
            || { echo "empreinte SHA-256 incorrecte : $url" >&2; return 1; }
        mv "$fichier.part" "$fichier"
    fi
}

# nom du dossier contenu dans l'archive ffmpeg de la plateforme $1 (linux64, win64)
nom_ffmpeg() {
    echo "ffmpeg-$FFMPEG_ETAT-$1-lgpl-shared-$FFMPEG_VERSION"
}

# télécharge l'archive ffmpeg de la plateforme $1, au format $2 (tar.xz, zip) ; affiche son chemin
telecharge_ffmpeg() {
    local archive
    archive=$(nom_ffmpeg "$1").$2
    telecharge "$FFMPEG_URL/$archive" "$CACHE/ffmpeg/$archive" "${FFMPEG_SHA256[$1.$2]}" || return 1
    echo "$CACHE/ffmpeg/$archive"
}

# bibliothèque standard de Python ($1 : dossier lib/python3.X) copiée dans $2, sans les tests, les
# interfaces graphiques, les paquets installés ni les fichiers compilés
copie_python() {
    local source=$1 dest=$2
    mkdir -p "$dest"
    (cd "$source" && tar -cf - \
        --exclude='./test' --exclude='./idlelib' --exclude='./tkinter' --exclude='./turtledemo' \
        --exclude='./ensurepip' --exclude='./lib2to3' --exclude='./site-packages' --exclude='./dist-packages' \
        --exclude='./config-*' --exclude='__pycache__' --exclude='*.pyc' --exclude='./pydoc_data' \
        --exclude='./venv' --exclude='./unittest/test' --exclude='./sqlite3/test' --exclude='./ctypes/test' \
        --exclude='./idle_test' .) | (cd "$dest" && tar -xf -)
}

# Le paquet NumPy de l'interpréteur lié, y compris ses bibliothèques et notices éventuelles.
copie_numpy() {
    local python=$1 dest=$2 source base
    source=$("$python" -I -c 'from pathlib import Path; import numpy; print(Path(numpy.__file__).parent.as_posix())' | tr -d '\r')
    base=$(dirname "$source")
    mkdir -p "$dest/numpy"
    (cd "$source" && tar -cf - --exclude=__pycache__ --exclude='*.pyc' --exclude=tests .) |
        (cd "$dest/numpy" && tar -xf -)
    local f
    for f in "$base"/numpy.libs "$base"/numpy-*.dist-info; do
        if [ -d "$f" ]; then cp -R "$f" "$dest/"; fi
    done
}
