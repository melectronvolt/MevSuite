#include "copie_secours.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace mevsuite {

namespace {

const QString SEPARATEUR = u" -- "_s;

/// Chemin sans suffixe d'un fichier de secours, vide pour un autre fichier. L'identifiant sépare deux copies
/// du même travail, et le nom peut contenir des points.
QString base_de(const QFileInfo &fichier)
{
    static const QRegularExpression forme(u"^(.* -- [0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12})\\."_s);
    const auto trouve = forme.match(fichier.fileName());
    return trouve.hasMatch() ? fichier.absoluteDir().filePath(trouve.captured(1)) : QString();
}

QString titre_de(const QString &base)
{
    const QString nom = QFileInfo(base).fileName();
    return nom.left(nom.lastIndexOf(SEPARATEUR));
}

} // namespace

CopieSecours::CopieSecours(const QString &fichierReglages, const QString &logiciel, QString suffixe, QString annexe)
    : m_suffixe(std::move(suffixe))
    , m_annexe(std::move(annexe))
{
    if (!fichierReglages.isEmpty())
        m_dossier = QFileInfo(fichierReglages).absoluteDir().filePath(u"recuperation-"_s + logiciel);
}

std::unique_ptr<QLockFile> CopieSecours::verrouille(const QString &base) const
{
    auto verrou = std::make_unique<QLockFile>(base + u".verrou"_s);
    // Une séance peut durer des heures : seul l'arrêt du processus rend son verrou caduc, pas son âge.
    verrou->setStaleLockTime(0);
    if (!verrou->tryLock(0))
        return {};
    return verrou;
}

bool CopieSecours::reserve(const QString &titre)
{
    oublie();
    if (!possible() || !QDir().mkpath(m_dossier))
        return false;
    static const QRegularExpression interdits(u"[^\\p{L}\\p{N} ._()-]+"_s);
    QString nom = titre;
    nom = nom.replace(interdits, u"-"_s).left(60).trimmed();
    const QString base = QDir(m_dossier).filePath(nom + SEPARATEUR + QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_verrou = verrouille(base);
    if (!m_verrou)
        return false;
    m_base = base;
    m_abandon = std::make_shared<std::atomic_bool>(false);
    return true;
}

bool CopieSecours::reprend(const QString &chemin)
{
    const QString base = base_de(QFileInfo(chemin));
    auto verrou = base.isEmpty() ? nullptr : verrouille(base);
    if (!verrou || !QFileInfo::exists(chemin))
        return false;
    oublie();
    m_base = base;
    m_verrou = std::move(verrou);
    m_abandon = std::make_shared<std::atomic_bool>(false);
    return true;
}

void CopieSecours::oublie()
{
    if (!m_verrou)
        return;
    // Dans cet ordre : une écriture qui se termine maintenant voit l'abandon et efface elle-même son fichier.
    *m_abandon = true;
    efface(m_base);
    m_verrou.reset();
    m_abandon.reset();
    m_base.clear();
}

CopieSecours::Ecriture CopieSecours::ecriture_de(const QString &chemin) const
{
    Ecriture e;
    e.m_chemin = chemin;
    e.m_abandon = m_abandon;
    return e;
}

void CopieSecours::efface(const QString &base) const
{
    for (const QFileInfo &fichier : QDir(m_dossier).entryInfoList(QDir::Files | QDir::Hidden)) {
        if (base_de(fichier) == base && fichier.suffix() != u"verrou")
            QFile::remove(fichier.absoluteFilePath());
    }
}

QList<CopieSecours::Trouvee> CopieSecours::cherche() const
{
    QList<Trouvee> copies;
    if (!possible())
        return copies;
    QSet<QString> bases;
    for (const QFileInfo &fichier : QDir(m_dossier).entryInfoList(QDir::Files | QDir::Hidden)) {
        if (const QString base = base_de(fichier); !base.isEmpty())
            bases.insert(base);
    }
    for (const QString &base : std::as_const(bases)) {
        const auto verrou = verrouille(base);
        if (!verrou)
            continue; // travail encore ouvert dans une autre fenêtre
        const QFileInfo fichier(base + m_suffixe);
        if (fichier.exists() && (m_annexe.isEmpty() || QFileInfo::exists(base + m_annexe)))
            copies.append({fichier.absoluteFilePath(), titre_de(base), fichier.lastModified()});
        else
            efface(base);
    }
    std::ranges::sort(copies, std::ranges::greater{}, &Trouvee::date);
    return copies;
}

std::optional<QString> CopieSecours::propose(QWidget *parent, const TextesSecours &t) const
{
    QList<Trouvee> copies = cherche();
    if (copies.isEmpty())
        return {};
    QDialog boite(parent);
    boite.setObjectName(u"recuperation"_s);
    boite.setWindowTitle(t.titre);
    auto *disposition = new QVBoxLayout(&boite);
    auto *explication = new QLabel(t.explication);
    explication->setTextFormat(Qt::PlainText);
    explication->setWordWrap(true);
    disposition->addWidget(explication);
    auto *liste = new QListWidget;
    liste->setAccessibleName(t.titre);
    for (const Trouvee &copie : copies) {
        liste->addItem(u"%1 — %2"_s.arg(copie.titre, QLocale::c().toString(copie.date.toLocalTime(), t.formatDate)));
    }
    liste->setCurrentRow(0);
    liste->setMinimumSize(liste->fontMetrics().averageCharWidth() * 56, liste->fontMetrics().height() * 6);
    disposition->addWidget(liste);

    auto *boutons = new QDialogButtonBox;
    auto *recuperer = boutons->addButton(t.recuperer, QDialogButtonBox::AcceptRole);
    auto *supprimer = boutons->addButton(t.supprimer, QDialogButtonBox::DestructiveRole);
    auto *plusTard = boutons->addButton(t.plusTard, QDialogButtonBox::RejectRole);
    for (QPushButton *bouton : {recuperer, supprimer, plusTard})
        bouton->setIcon({});
    recuperer->setDefault(true);
    disposition->addWidget(boutons);
    QObject::connect(boutons, &QDialogButtonBox::accepted, &boite, &QDialog::accept);
    QObject::connect(boutons, &QDialogButtonBox::rejected, &boite, &QDialog::reject);
    QObject::connect(liste, &QListWidget::itemActivated, &boite, &QDialog::accept);
    QObject::connect(supprimer, &QPushButton::clicked, &boite, [&] {
        const int rang = liste->currentRow();
        if (rang < 0)
            return;
        QMessageBox question(QMessageBox::NoIcon, t.titre, t.confirmeSuppression.arg(liste->currentItem()->text()),
                             QMessageBox::NoButton, &boite);
        question.setObjectName(u"confirmeSuppression"_s);
        question.setTextFormat(Qt::PlainText);
        auto *oui = question.addButton(t.supprimer, QMessageBox::DestructiveRole);
        auto *non = question.addButton(t.annuler, QMessageBox::RejectRole);
        question.setDefaultButton(non);
        question.setEscapeButton(non);
        question.exec();
        if (question.clickedButton() != oui)
            return;
        const QString base = base_de(QFileInfo(copies[rang].chemin));
        if (const auto verrou = verrouille(base))
            efface(base);
        copies.removeAt(rang);
        delete liste->takeItem(rang);
        if (copies.isEmpty())
            boite.reject();
    });
    if (boite.exec() != QDialog::Accepted || liste->currentRow() < 0)
        return {};
    return copies[liste->currentRow()].chemin;
}

} // namespace mevsuite
