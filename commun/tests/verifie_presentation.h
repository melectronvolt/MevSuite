// Même parcours clavier dans les quatre applications, sur une séance déjà ouverte.
#pragma once

#include <QApplication>
#include <QDir>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QScopeGuard>
#include <QTest>

inline void verifie_presentation(QMainWindow &fenetre, const QString &logiciel)
{
    auto *action = fenetre.findChild<QAction *>(QStringLiteral("modePresentation"));
    QVERIFY(action && action->isCheckable() && !action->isChecked());
    const auto menus = fenetre.menuBar()->actions();
    QVERIFY(!menus.isEmpty());
    const QMenu *fichier = menus.first()->menu();
    QVERIFY(fichier && fichier->actions().contains(action));
    QCOMPARE(action->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_F11));
    fenetre.activateWindow();
    QTRY_VERIFY(fenetre.isActiveWindow());

    // Même si un essai échoue, rendre sa police initiale à l'application.
    const auto retour = qScopeGuard([&] {
        action->setChecked(false);
        QTest::keyClick(&fenetre, Qt::Key_0, Qt::ControlModifier);
    });
    const auto taillePolice = [] {
        const QFont police = QApplication::font();
        return police.pointSizeF() > 0 ? police.pointSizeF() : double(police.pixelSize());
    };
    // Partir de 90 % permet de vérifier l'agrandissement même sur un petit écran.
    QTest::keyClick(&fenetre, Qt::Key_Minus, Qt::ControlModifier);
    const double tailleInitiale = taillePolice();
    const QSize tailleFenetre = fenetre.size();
    QTest::keyClick(&fenetre, Qt::Key_F11, Qt::ControlModifier);
    QTRY_VERIFY(fenetre.isFullScreen() && action->isChecked());
    QTRY_VERIFY(taillePolice() > tailleInitiale);

    // Les réglages de projection ne doivent pas modifier le bureau.
    QTest::keyClick(&fenetre, Qt::Key_Minus, Qt::ControlModifier);
    QTest::keyClick(&fenetre, Qt::Key_Minus, Qt::ControlModifier);
    QTest::keyClick(&fenetre, Qt::Key_Escape);
    QTRY_VERIFY(!fenetre.isFullScreen() && !action->isChecked());
    QTRY_COMPARE(fenetre.size(), tailleFenetre);
    QCOMPARE(taillePolice(), tailleInitiale);

    // Vérifier aussi le menu et le retour à une fenêtre maximisée.
    QTest::keyClick(&fenetre, Qt::Key_0, Qt::ControlModifier);
    fenetre.showMaximized();
    QTRY_VERIFY(fenetre.isMaximized());
    const double tailleNormale = taillePolice();
    action->trigger();
    QTRY_VERIFY(fenetre.isFullScreen());
    if (fenetre.width() >= 1024)
        QTRY_VERIFY(taillePolice() > tailleNormale);
    const QString captures = qEnvironmentVariable("MEVSUITE_CAPTURES_PRESENTATION");
    if (!captures.isEmpty()) {
        QTest::qWait(250);
        QVERIFY(QDir().mkpath(captures));
        QVERIFY(fenetre.grab().save(QDir(captures).filePath(logiciel + QStringLiteral(".png"))));
    }
    QTest::keyClick(&fenetre, Qt::Key_F11, Qt::ControlModifier);
    QTRY_VERIFY(!fenetre.isFullScreen() && fenetre.isMaximized());
    QVERIFY(!action->isChecked());
    QCOMPARE(taillePolice(), tailleNormale);

    // Certains bureaux offrent leur propre commande pour quitter le plein écran.
    action->trigger();
    QTRY_VERIFY(fenetre.isFullScreen());
    fenetre.showNormal();
    QTRY_VERIFY(!action->isChecked());
    QCOMPARE(taillePolice(), tailleNormale);
}
