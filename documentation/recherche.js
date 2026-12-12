// Les liens restent tous accessibles si le navigateur désactive JavaScript.
const champ = document.querySelector("#terme");
const rubriques = document.querySelectorAll("#rubriques section");
const compteur = document.querySelector("#nombre");

function normaliser(texte) {
    const sansAccents = texte.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "");
    return sansAccents.replace(/[-’'+]/g, " ");
}

function filtrer() {
    const mots = normaliser(champ.value).split(/\s+/).filter(Boolean);
    let total = 0;
    for (const rubrique of rubriques) {
        const titre = rubrique.querySelector("h2").textContent;
        let visibles = 0;
        for (const ligne of rubrique.querySelectorAll("li")) {
            // Le vocabulaire du TP peut différer du nom de la commande (étalonnage, étalonner).
            const motsCles = ligne.dataset.mots || "";
            const texte = normaliser([titre, ligne.textContent, motsCles].join(" "));
            ligne.hidden = !mots.every(mot => texte.includes(mot));
            if (!ligne.hidden) visibles++;
        }
        rubrique.hidden = visibles === 0;
        total += visibles;
    }
    compteur.textContent = total === 0 ? "Aucune rubrique trouvée. Essayez un seul mot."
        : total === 1 ? "1 rubrique" : total + " rubriques";
}

champ.addEventListener("input", filtrer);
document.querySelector("#efface").addEventListener("click", () => {
    champ.value = "";
    filtrer();
    champ.focus();
});
document.querySelector("#recherche").hidden = false;
filtrer();
