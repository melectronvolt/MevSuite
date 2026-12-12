"""Construit le guide hors connexion et contrôle les liens du dossier distribué."""

import argparse
import posixpath
import re
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit
from zipfile import ZIP_DEFLATED, ZipFile

RACINE = Path(__file__).resolve().parents[1]
NOTICES = {
    "mevpix": "mevpix/assets/help",
    "mevcine": "mevcine/data/help",
    "mevreg": "mevreg/assets/help",
    "mevsono": "mevsono/assets/help",
}


class Page(HTMLParser):
    """Relève aussi les cibles des liens internes, par exemple #etalonnage."""

    def __init__(self, nom, contenu):
        super().__init__()
        self.nom = nom
        self.ancres = set()
        self.liens = []
        self.feed(contenu)
        self.close()

    def handle_starttag(self, balise, attributs):
        for cle, valeur in attributs:
            if cle == "id":
                if valeur in self.ancres:
                    raise ValueError(f"{self.nom} contient deux fois l’identifiant {valeur}")
                self.ancres.add(valeur)
            if cle in ("href", "src") and valeur:
                self.liens.append(valeur)


def version_suite():
    versions = set()
    for logiciel in NOTICES:
        cmake = (RACINE / logiciel / "CMakeLists.txt").read_text(encoding="utf-8")
        versions.add(re.search(r"VERSION (\d+\.\d+\.\d+)", cmake).group(1))
    if len(versions) != 1:
        raise ValueError(f"Versions différentes dans la suite {versions}")
    return versions.pop()


def adapter_notice(chemin, version):
    """Reprend les mêmes fichiers que la touche F1, sans exiger les logiciels."""
    texte = (RACINE / chemin).read_text(encoding="utf-8")
    texte = texte.replace("{{version}}", version).replace("<!--mevcine-version-->", " · " + version)
    anglais = '<html lang="en">' in texte
    if anglais:
        formats = "Press F1 in MeVPix to see the image formats detected on your computer."
        retour = "Back to MevSuite"
    else:
        formats = "Appuyez sur F1 dans MeVPix pour consulter la liste des formats détectés sur votre poste."
        retour = "Retour au guide MevSuite"
    texte = texte.replace("{{formats}}", formats)

    # Insérer le retour dans le sommaire de chaque notice, à côté de ses autres liens.
    cible = posixpath.relpath("index.html", posixpath.dirname(chemin))
    lien = f'<a href="{cible}">{retour}</a>'
    return texte.replace("</nav>", lien + "</nav>", 1)


def rassembler_fichiers(version):
    fichiers = {}
    accueil = (RACINE / "documentation/index.html").read_text(encoding="utf-8")
    # Dans l’archive, index.html se trouve directement à côté des quatre dossiers.
    fichiers["index.html"] = accueil.replace('"../mev', '"mev').encode()
    for nom in ("guide.css", "recherche.js"):
        fichiers[nom] = (RACINE / "documentation" / nom).read_bytes()

    for dossier in NOTICES.values():
        for page in sorted((RACINE / dossier).rglob("*.html")):
            nom = page.relative_to(RACINE).as_posix()
            fichiers[nom] = adapter_notice(nom, version).encode()
    return fichiers


def verifier_et_completer(fichiers):
    """Suit les liens locaux pour inclure uniquement les ressources et TP cités."""
    pages = {}
    for nom, donnees in fichiers.items():
        if nom.endswith(".html"):
            texte = donnees.decode()
            if "{{" in texte or "<!--mevcine-version-->" in texte:
                raise ValueError(f"Texte à compléter dans {nom}")
            pages[nom] = Page(nom, texte)

    total = 0
    for nom, page in pages.items():
        for lien in page.liens:
            adresse = urlsplit(lien)
            if adresse.scheme in ("https", "http", "mailto"):
                continue
            cible = nom
            if adresse.path:
                cible = posixpath.normpath(posixpath.join(posixpath.dirname(nom), unquote(adresse.path)))
            if cible not in fichiers:
                source = (RACINE / cible).resolve()
                if (adresse.scheme or adresse.netloc or not source.is_relative_to(RACINE)
                        or source.suffix not in {".css", ".js", ".svg", ".png", ".wav", ".mp4", ".csv"}
                        or not source.is_file()):
                    raise ValueError(f"Lien introuvable ou non portable dans {nom} → {lien}")
                fichiers[cible] = source.read_bytes()
            if adresse.fragment and (cible not in pages or unquote(adresse.fragment) not in pages[cible].ancres):
                raise ValueError(f"Ancre introuvable dans {nom} → {lien}")
            total += 1
    print(f"{len(pages)} pages, {total} liens locaux vérifiés, {len(fichiers)} fichiers")


def main():
    arguments = argparse.ArgumentParser(description=__doc__)
    arguments.add_argument("--sortie", type=Path, default=RACINE / "dist", help="Dossier où écrire le ZIP")
    sortie = arguments.parse_args().sortie
    version = version_suite()
    fichiers = rassembler_fichiers(version)
    verifier_et_completer(fichiers)

    sortie.mkdir(parents=True, exist_ok=True)
    destination = sortie / f"MevSuite-{version}-documentation.zip"
    with ZipFile(destination, "w", compression=ZIP_DEFLATED) as archive:
        for nom, donnees in sorted(fichiers.items()):
            archive.writestr(nom, donnees)
    with ZipFile(destination) as archive:
        if archive.testzip() is not None:
            raise ValueError(f"Archive défectueuse {destination}")
    print(destination)


if __name__ == "__main__":
    main()
