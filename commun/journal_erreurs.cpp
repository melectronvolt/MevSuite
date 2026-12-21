#include "journal_erreurs.h"

#include "ecriture_fichier.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QSysInfo>
#include <QThread>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#if __has_include(<execinfo.h>)
#include <execinfo.h>
#define CRASH_BACKTRACE 1
#endif
#endif

using namespace Qt::StringLiterals;

namespace journal {

namespace {

QString g_cheminJournal;
Logiciel g_logiciel{};
QtMessageHandler g_ancienGestionnaire = nullptr;
std::atomic_flag g_erreurEnCours = ATOMIC_FLAG_INIT;
QString g_programmeRelance; // programme relancé pour montrer la boîte (vide : aucun)

/// Au-delà de cette taille, le journal repart de zéro au démarrage suivant.
constexpr qint64 TAILLE_MAX_JOURNAL = 1024 * 1024;

/// Fin de la première ligne d'une erreur, après sa date : logiciel, version, système.
QString en_tete()
{
    return u" %1 %2 (%3 %4)\n"_s.arg(g_logiciel.nom, g_logiciel.version, QSysInfo::productType(), QSysInfo::currentCpuArchitecture());
}

char *ecrit_date(char *out);

/// Ajoute l'erreur à la fin du journal ; renvoie son chemin si l'écriture a réussi.
QString ecrit_journal(const QString &message)
{
    if (g_cheminJournal.isEmpty())
        return {};
    QDir().mkpath(QFileInfo(g_cheminJournal).absolutePath());
    QFile file(g_cheminJournal);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return {};
    char date[64];
    const QString text = QString::fromLatin1(date, ecrit_date(date) - date) + en_tete() + message + u"\n\n"_s;
    return ecrit_tout(file, text.toUtf8()) && file.flush() ? QDir::toNativeSeparators(g_cheminJournal) : QString();
}

void montre(const QString &message, const QString &log)
{
    const QString text = g_logiciel.messageErreur(message, log);
    std::fprintf(stderr, "%s\n", text.toLocal8Bit().constData());
    // Boîte de message depuis le fil de l'interface, si l'affichage fonctionne ; ailleurs (fil de
    // calcul), c'est une copie du programme qui la montre.
    if (qobject_cast<QApplication *>(QCoreApplication::instance())
        && QThread::currentThread() == QCoreApplication::instance()->thread())
        QMessageBox::critical(nullptr, g_logiciel.nom, text);
    else if (!g_programmeRelance.isEmpty())
        QProcess::startDetached(g_programmeRelance, {u"--crash"_s, log, message});
}

[[noreturn]] void rapport(const QString &message)
{
    // Une seconde erreur pendant l'affichage de la première (boîte de message) ferme directement.
    if (!g_erreurEnCours.test_and_set())
        montre(message, ecrit_journal(message));
    std::abort();
}

void sur_arret()
{
    QString message = u"?"_s;
    if (const std::exception_ptr error = std::current_exception()) {
        try {
            std::rethrow_exception(error);
        } catch (const std::exception &e) {
            message = QString::fromLocal8Bit(e.what());
        } catch (...) {
            message = u"exception"_s;
        }
    }
    rapport(message);
}

void sur_message(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type != QtFatalMsg) {
        if (g_ancienGestionnaire)
            g_ancienGestionnaire(type, context, message);
        return;
    }
    QString detail = message;
    if (context.file)
        detail += u" (%1:%2)"_s.arg(QString::fromUtf8(context.file)).arg(context.line);
    rapport(detail);
}

// --- plantage ----------------------------------------------------------------------------------
// Pendant un plantage, la mémoire du programme peut être abîmée : le gestionnaire n'alloue rien et
// n'utilise que des appels du système. Chemin du journal, en-tête et programme à relancer sont
// préparés à l'installation.

QByteArray g_header;
char g_cause[96]; // « Signal 11 (SIGSEGV) », écrit par le gestionnaire

char *ecrit_texte(char *out, const char *text)
{
    while (*text)
        *out++ = *text++;
    return out;
}

/// Nombre en base 10 ou 16, complété par des zéros jusqu'à `largeur` chiffres.
char *ecrit_nombre(char *out, std::uint64_t value, unsigned base, int largeur = 1)
{
    char digits[24];
    int n = 0;
    do {
        digits[n++] = "0123456789ABCDEF"[value % base];
        value /= base;
    } while (value || n < largeur);
    while (n)
        *out++ = digits[--n];
    return out;
}

/// « [aaaa-mm-jj hh:mm:ss UTC] ». Le calcul n'alloue rien : il sert aussi pendant un plantage.
char *ecrit_date(char *out)
{
    using namespace std::chrono;
    const auto maintenant = floor<seconds>(system_clock::now());
    const auto jour = floor<days>(maintenant);
    const year_month_day date{jour};
    const hh_mm_ss heure{maintenant - jour};
    out = ecrit_nombre(ecrit_texte(out, "["), static_cast<std::uint64_t>(static_cast<int>(date.year())), 10, 4);
    out = ecrit_nombre(ecrit_texte(out, "-"), static_cast<unsigned>(date.month()), 10, 2);
    out = ecrit_nombre(ecrit_texte(out, "-"), static_cast<unsigned>(date.day()), 10, 2);
    out = ecrit_nombre(ecrit_texte(out, " "), static_cast<std::uint64_t>(heure.hours().count()), 10, 2);
    out = ecrit_nombre(ecrit_texte(out, ":"), static_cast<std::uint64_t>(heure.minutes().count()), 10, 2);
    out = ecrit_nombre(ecrit_texte(out, ":"), static_cast<std::uint64_t>(heure.seconds().count()), 10, 2);
    return ecrit_texte(out, " UTC]");
}

#ifdef Q_OS_WIN

std::wstring g_cheminNatif;
std::wstring g_program; // vide : pas de relance
wchar_t g_command[4 * MAX_PATH + 200];

const char *nom_exception(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
    }
    return nullptr;
}

/// Faux si l'écriture a échoué (disque plein…).
bool ecrit_brut(HANDLE file, const char *data, std::size_t size)
{
    DWORD written = 0;
    while (size > 0 && WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) && written > 0) {
        data += written;
        size -= written;
    }
    return size == 0;
}

/// Une ligne de la pile d'appels : « module(+0xdécalage) ».
void ecrit_cadre_pile(HANDLE file, void *address)
{
    char line[4 * MAX_PATH + 40];
    char *end = line;
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module)
        && GetModuleFileNameW(module, path, MAX_PATH) > 0) {
        const wchar_t *name = path;
        for (const wchar_t *p = path; *p; ++p)
            if (*p == L'\\' || *p == L'/')
                name = p + 1;
        const int n = WideCharToMultiByte(CP_UTF8, 0, name, -1, end, 4 * MAX_PATH, nullptr, nullptr);
        end += n > 0 ? n - 1 : 0;
        const auto decalage = reinterpret_cast<std::uintptr_t>(address) - reinterpret_cast<std::uintptr_t>(module);
        end = ecrit_texte(end, "(+0x");
        end = ecrit_nombre(end, decalage, 16);
        end = ecrit_texte(end, ")");
    } else {
        end = ecrit_nombre(ecrit_texte(end, "0x"), reinterpret_cast<std::uintptr_t>(address), 16);
    }
    *end++ = '\n';
    ecrit_brut(file, line, static_cast<std::size_t>(end - line));
}

/// Ajoute `text` à la commande ; nul si elle déborde.
wchar_t *ajoute_texte(wchar_t *out, const wchar_t *text)
{
    for (; out && *text; ++text) {
        if (out == std::end(g_command) - 1)
            return nullptr;
        *out++ = *text;
    }
    return out;
}

LONG WINAPI sur_exception(EXCEPTION_POINTERS *info)
{
    const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    // exception C++ que rien n'a rattrapée (codes de GCC) : elle repart, et le programme appelle
    // std::terminate (sur_arret, qui note son message), comme avec le gestionnaire de démarrage
    // de MinGW que celui-ci remplace
    if ((code & 0x20FFFFFF) == 0x20474343 && !(info->ExceptionRecord->ExceptionFlags & EXCEPTION_NONCONTINUABLE))
        return EXCEPTION_CONTINUE_EXECUTION;
    // un plantage pendant la boîte d'une erreur fatale : rien de plus
    if (!g_erreurEnCours.test_and_set()) {
        char *cause = ecrit_nombre(ecrit_texte(g_cause, "Exception 0x"), code, 16);
        if (const char *nom = nom_exception(code)) {
            cause = ecrit_texte(cause, " (");
            cause = ecrit_texte(cause, nom);
            cause = ecrit_texte(cause, ")");
        }
        *cause = '\0';
        bool logged = false;
        const HANDLE file = g_cheminNatif.empty() ? INVALID_HANDLE_VALUE
                                              : CreateFileW(g_cheminNatif.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                                            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            char date[64];
            const bool written = ecrit_brut(file, date, static_cast<std::size_t>(ecrit_date(date) - date))
                && ecrit_brut(file, g_header.constData(), static_cast<std::size_t>(g_header.size()))
                && ecrit_brut(file, g_cause, std::strlen(g_cause)) && ecrit_brut(file, "\n", 1);
            void *frames[62];
            const USHORT n = CaptureStackBackTrace(0, 62, frames, nullptr);
            for (USHORT i = 0; i < n; ++i)
                ecrit_cadre_pile(file, frames[i]);
            ecrit_brut(file, "\n", 1);
            logged = CloseHandle(file) != 0 && written;
        }
        if (!g_program.empty()) {
            // "programme" --crash "journal" "cause"
            wchar_t causeWide[std::size(g_cause)];
            std::size_t i = 0;
            for (; g_cause[i]; ++i)
                causeWide[i] = static_cast<wchar_t>(g_cause[i]);
            causeWide[i] = L'\0';
            wchar_t *end = ajoute_texte(g_command, L"\"");
            end = ajoute_texte(end, g_program.c_str());
            end = ajoute_texte(end, L"\" --crash \"");
            end = ajoute_texte(end, logged ? g_cheminNatif.c_str() : L"");
            end = ajoute_texte(end, L"\" \"");
            end = ajoute_texte(end, causeWide);
            end = ajoute_texte(end, L"\"");
            if (end) {
                *end = L'\0';
                STARTUPINFOW startup{};
                startup.cb = sizeof startup;
                PROCESS_INFORMATION process{};
                if (CreateProcessW(nullptr, g_command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
                    CloseHandle(process.hThread);
                    CloseHandle(process.hProcess);
                }
            }
        }
    }
    // le programme s'arrête, sans la fenêtre d'erreur du système en plus de la nôtre
    return EXCEPTION_EXECUTE_HANDLER;
}

void installe_gestion_plantages(const QString &cheminJournal, const QString &program)
{
    g_cheminNatif = cheminJournal.isEmpty() ? std::wstring() : QDir::toNativeSeparators(cheminJournal).toStdWString();
    g_program = QDir::toNativeSeparators(program).toStdWString();
    // débordement de la pile : de quoi écrire le journal et relancer le programme
    ULONG reserve = 64 * 1024;
    SetThreadStackGuarantee(&reserve);
    SetUnhandledExceptionFilter(sur_exception);
}

#else

QByteArray g_cheminNatif;
QByteArray g_program; // vide : pas de relance
alignas(16) char g_signalStack[1 << 16]; // un débordement de la pile plante aussi

/// Faux si l'écriture a échoué (disque plein…).
bool ecrit_brut(int fd, const char *data, std::size_t size)
{
    while (size > 0) {
        const ssize_t n = ::write(fd, data, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        data += n;
        size -= static_cast<std::size_t>(n);
    }
    return true;
}

const char *nom_signal(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGFPE: return "SIGFPE";
    case SIGILL: return "SIGILL";
    case SIGABRT: return "SIGABRT";
    }
    return "?";
}

/// Copie du programme, sans les fonctions d'avant `fork` (verrous de l'allocation de mémoire,
/// peut-être pris par le fil qui plante).
pid_t duplique_processus()
{
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
    return ::_Fork();
#else
    return ::fork();
#endif
}

void sur_signal(int sig)
{
    // un plantage pendant la boîte d'une erreur fatale, ou son `abort` : rien de plus
    if (!g_erreurEnCours.test_and_set()) {
        char *cause = ecrit_nombre(ecrit_texte(g_cause, "Signal "), static_cast<unsigned>(sig), 10);
        cause = ecrit_texte(cause, " (");
        cause = ecrit_texte(cause, nom_signal(sig));
        *ecrit_texte(cause, ")") = '\0';
        bool logged = false;
        const int fd = g_cheminNatif.isEmpty() ? -1 : ::open(g_cheminNatif.constData(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (fd >= 0) {
            char date[64];
            const bool written = ecrit_brut(fd, date, static_cast<std::size_t>(ecrit_date(date) - date))
                && ecrit_brut(fd, g_header.constData(), static_cast<std::size_t>(g_header.size()))
                && ecrit_brut(fd, g_cause, std::strlen(g_cause)) && ecrit_brut(fd, "\n", 1);
#ifdef CRASH_BACKTRACE
            void *frames[64];
            backtrace_symbols_fd(frames, backtrace(frames, 64), fd);
#endif
            ecrit_brut(fd, "\n", 1);
            logged = ::close(fd) == 0 && written;
        }
        if (!g_program.isEmpty() && duplique_processus() == 0) {
            sigset_t none;
            sigemptyset(&none);
            sigprocmask(SIG_SETMASK, &none, nullptr);
            char flag[] = "--crash", noLog[] = "";
            char *const argv[] = {const_cast<char *>(g_program.constData()), flag,
                                  logged ? const_cast<char *>(g_cheminNatif.constData()) : noLog, g_cause, nullptr};
            ::execv(argv[0], argv);
            ::_exit(127);
        }
    }
    // fin habituelle : fichier core, rapport du système
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

void installe_gestion_plantages(const QString &cheminJournal, const QString &program)
{
    g_cheminNatif = cheminJournal.isEmpty() ? QByteArray() : QFile::encodeName(cheminJournal);
    g_program = QFile::encodeName(program);
#ifdef CRASH_BACKTRACE
    // premier appel ici : il charge une bibliothèque, ce qui alloue de la mémoire
    void *frame = nullptr;
    backtrace(&frame, 1);
#endif
    stack_t stack{};
    stack.ss_sp = g_signalStack;
    stack.ss_size = sizeof g_signalStack;
    ::sigaltstack(&stack, nullptr);
    struct sigaction action {};
    action.sa_handler = sur_signal;
    action.sa_flags = SA_RESETHAND | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (int sig : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT})
        ::sigaction(sig, &action, nullptr);
}

#endif

/// Programme relancé pour montrer la boîte. AppImage : l'image elle-même (son dossier monté
/// disparaît avec le programme) ; APPIMAGE passe aussi aux programmes qu'une AppImage lance : il ne
/// compte que pour un programme de son dossier (APPDIR).
QString relance_programme()
{
    const QString program = QCoreApplication::applicationFilePath();
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (appImage.isEmpty())
        return program;
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (appDir.isEmpty())
        return appImage;
    const QString dir = QFileInfo(appDir).canonicalFilePath();
    return !dir.isEmpty() && program.startsWith(dir + u'/') ? appImage : program;
}

} // namespace

void installe(const QString &cheminJournal, const Logiciel &logiciel, bool relance)
{
    g_cheminJournal = cheminJournal;
    g_logiciel = logiciel;
    std::set_terminate(sur_arret);
#ifdef _MSC_VER
    // Avec le runtime Microsoft, set_terminate ne règle que le fil courant.
    // Un autre fil qui laisse échapper une exception appelle abort(). À cet instant,
    // le signal synchrone permet encore de lire l'exception de ce fil.
    std::signal(SIGABRT, [](int) {
        if (!g_erreurEnCours.test())
            sur_arret();
    });
#endif
    g_ancienGestionnaire = qInstallMessageHandler(sur_message);
    g_header = en_tete().toUtf8();
    if (const QFileInfo journal(cheminJournal); !cheminJournal.isEmpty()) {
        QDir().mkpath(journal.absolutePath());
        if (journal.size() > TAILLE_MAX_JOURNAL)
            QFile::remove(cheminJournal);
    }
    g_programmeRelance = relance ? relance_programme() : QString();
    installe_gestion_plantages(cheminJournal, g_programmeRelance);
}

bool montre_plantage(const QStringList &arguments, const Logiciel &logiciel)
{
    const qsizetype i = arguments.indexOf(u"--crash"_s);
    if (i < 0)
        return false;
    g_logiciel = logiciel;
    const QString log = arguments.value(i + 1);
    montre(arguments.value(i + 2, u"?"_s), log.isEmpty() ? QString() : QDir::toNativeSeparators(log));
    return true;
}

} // namespace journal
