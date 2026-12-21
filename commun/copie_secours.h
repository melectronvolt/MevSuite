// Copie de secours du travail en cours. Chaque fenêtre écrit la sienne dans un dossier placé à côté des
// réglages et la supprime quand le travail est enregistré ou abandonné. Une copie qui reste vient donc d'un
// plantage, d'une coupure de courant ou d'une session fermée de force.

#pragma once

#include <QDateTime>
#include <QFile>
#include <QList>
#include <QLockFile>
#include <QString>

#include <atomic>
#include <memory>
#include <optional>

class QWidget;

namespace mevsuite {

struct TextesSecours {
    QString commande;     ///< dans le menu Fichier
    QString titre;        ///< de la fenêtre
    QString explication;  ///< au-dessus de la liste
    QString recuperer;
    QString supprimer;
    QString plusTard;
    QString formatDate;
    QString annuler;
    QString confirmeSuppression;  ///< %1 : nom et date de la copie
    QString recuperee;            ///< message après la récupération
    QString indisponible;         ///< reprise entre-temps par une autre fenêtre
    QString echec;                ///< la copie n'a pas pu être écrite
};

class CopieSecours {
public:
    struct Trouvee {
        QString chemin;
        QString titre;
        QDateTime date;
    };

    /// Écriture confiée à un autre fil. Si le travail est enregistré ou abandonné entre-temps, le fichier
    /// disparaît dès la fin de l'écriture.
    class Ecriture {
    public:
        template <typename F> bool lance(F ecrit) const
        {
            const bool reussie = !*m_abandon && ecrit(m_chemin);
            if (*m_abandon)
                QFile::remove(m_chemin);
            return reussie;
        }

    private:
        friend class CopieSecours;
        QString m_chemin;
        std::shared_ptr<const std::atomic_bool> m_abandon;
    };

    /// Sans fichier de réglages, aucune copie n'est faite. `annexe` : suffixe d'un second fichier, sans lequel
    /// la copie serait inutilisable (la photo, à côté des mesures).
    CopieSecours(const QString &fichierReglages, const QString &logiciel, QString suffixe, QString annexe = {});

    bool possible() const { return !m_dossier.isEmpty(); }
    /// Vrai quand cette fenêtre possède une copie, même pas encore écrite.
    bool reservee() const { return m_verrou != nullptr; }
    QString chemin() const { return m_base + m_suffixe; }
    QString chemin_annexe() const { return m_base + m_annexe; }
    /// Second fichier d'une copie trouvée.
    QString annexe_de(const QString &chemin) const { return chemin.chopped(m_suffixe.size()) + m_annexe; }
    /// Choisit un nom et le verrouille. Les fichiers restent à écrire.
    bool reserve(const QString &titre);
    /// Prend possession d'une copie trouvée. Faux si une autre fenêtre l'a déjà reprise.
    bool reprend(const QString &chemin);
    /// Supprime la copie : le travail est enregistré ou abandonné.
    void oublie();

    Ecriture ecriture() const { return ecriture_de(chemin()); }
    Ecriture ecriture_annexe() const { return ecriture_de(chemin_annexe()); }

    /// Copies que personne n'utilise, de la plus récente à la plus ancienne. Efface au passage les restes
    /// inutilisables d'une écriture interrompue.
    QList<Trouvee> cherche() const;
    /// Laisse choisir une copie. L'utilisateur peut aussi en supprimer, ou remettre à plus tard.
    std::optional<QString> propose(QWidget *parent, const TextesSecours &t) const;

private:
    Ecriture ecriture_de(const QString &chemin) const;
    std::unique_ptr<QLockFile> verrouille(const QString &base) const;
    /// Tous les fichiers de cette copie, y compris un fichier temporaire laissé par un arrêt brutal.
    void efface(const QString &base) const;

    QString m_dossier, m_suffixe, m_annexe;
    QString m_base;  ///< chemin sans suffixe
    std::unique_ptr<QLockFile> m_verrou;
    std::shared_ptr<std::atomic_bool> m_abandon;
};

} // namespace mevsuite
