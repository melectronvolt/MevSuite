#include "core/csv.h"

#include "core/format.h"

#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>
#include <map>

#include <cmath>

using namespace Qt::StringLiterals;

namespace csv {

namespace {

bool ligne_vide(const QStringList &cells)
{
    return std::all_of(cells.begin(), cells.end(), [](const QString &c) { return c.isEmpty(); });
}

bool contient_mesure(const QStringList &row, Decimal decimal)
{
    static const QStringList manquantes{u"absent"_s, u"absente"_s, u"na"_s, u"n/a"_s, u"nan"_s, u"—"_s, u"-"_s};
    bool manque = false, autreTexte = false;
    for (const QString &cell : row) {
        if (nombre(cell, decimal))
            return true;
        if (manquantes.contains(cell.toLower()))
            manque = true;
        else if (!cell.isEmpty())
            autreTexte = true;
    }
    // « N/A » seul réserve une ligne vide. Dans « t;Na », les autres noms
    // indiquent un en-tête, même si le symbole du sodium ressemble à « NA ».
    return manque && !autreTexte;
}

/// Valeur la plus fréquente (la plus petite en cas d'égalité) ; 0 pour une liste vide.
int plus_frequent(const std::vector<int> &values)
{
    std::map<int, int> count;
    for (int v : values)
        ++count[v];
    int best = 0, most = 0;
    for (const auto &[v, n] : count)
        if (n > most) {
            best = v;
            most = n;
        }
    return best;
}

/// Choisit le séparateur qui donne le plus de lignes au même nombre de cases (au moins deux).
/// À égalité : tabulation, point-virgule, virgule, puis espaces. Une virgule qui couperait des
/// nombres séparés par des espaces (« 0,5 1,2 ») est écartée.
QChar detecte_separateur(const QStringList &lines)
{
    QStringList sample;
    for (const QString &l : lines) {
        if (!l.trimmed().isEmpty())
            sample << l;
        if (sample.size() >= 50)
            break;
    }
    static const QRegularExpression spacedDigits(u"\\d\\s+\\d"_s);
    QChar chosen = u';'; // une seule colonne, y compris un en-tête tel que « U (mV) »
    const bool virgulesDecimales = std::all_of(sample.begin(), sample.end(), [](const QString &line) {
        return !line.contains(u',') || lit_nombre(line).has_value();
    });
    qsizetype best = -1;
    for (QChar c : {QChar(u'\t'), QChar(u';'), QChar(u','), SPACES}) {
        if (c == u',' && virgulesDecimales)
            continue;
        std::vector<int> widths;
        qsizetype present = 0, penalty = 0;
        for (const QString &l : sample) {
            const QStringList cells = decoupe_ligne(l, c);
            widths.push_back(static_cast<int>(cells.size()));
            if (c == SPACES ? cells.size() > 1 : l.contains(c))
                ++present;
            if (c == u',' && std::any_of(cells.begin(), cells.end(), [](const QString &x) { return x.contains(spacedDigits); }))
                ++penalty;
        }
        if (present * 2 < sample.size())
            continue;
        const int usual = plus_frequent(widths);
        if (usual < 2)
            continue;
        const qsizetype score = std::count(widths.begin(), widths.end(), usual) - penalty;
        if (score > best) {
            best = score;
            chosen = c;
        }
    }
    return chosen;
}

QString retire_guillemets(const QString &s)
{
    QString t = s;
    if (t.size() >= 2 && t.startsWith(u'"') && t.endsWith(u'"'))
        t = t.mid(1, t.size() - 2);
    t.replace(u"\"\""_s, u"\""_s);
    return t;
}

QString texte_nombre(double v, bool decimalComma)
{
    if (!std::isfinite(v))
        return {};
    QString s = decimal_sans_exposant(v);
    if (decimalComma)
        s.replace(u'.', u',');
    return s;
}

/// Retrouver la paire extérieure de « flux (mol/(m²·s)) ».
qsizetype debut_unite(const QString &texte)
{
    if (!texte.endsWith(u')') && !texte.endsWith(u']'))
        return -1;
    const QChar fermeture = texte.back();
    const QChar ouverture = fermeture == u')' ? u'(' : u'[';
    int profondeur = 0;
    for (qsizetype i = texte.size() - 1; i >= 0; --i) {
        if (texte[i] == fermeture)
            ++profondeur;
        else if (texte[i] == ouverture && --profondeur == 0)
            return i;
    }
    return -1;
}

QString retire_crochets(QString unit)
{
    while (debut_unite(unit) == 0)
        unit = unit.mid(1, unit.size() - 2).trimmed();
    return unit;
}

} // namespace

static QStringList decoupe_texte(const QString &raw, bool collage)
{
    QString text = raw;
    if (text.startsWith(QChar(0xfeff)))
        text.remove(0, 1);
    // Fins de ligne Windows, Unix, ou des anciens Mac (retour chariot seul). Un champ entre guillemets
    // peut passer à la ligne (« "U (V⏎crête)" ») : il reste dans sa ligne, le saut devenant une espace.
    // Un guillemet jamais fermé n'en est pas un : la suite est découpée sans en tenir compte.
    QStringList lines;
    QString cur;
    bool quoted = false;
    qsizetype start = 0;
    QChar previous = u'\n';
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        const bool newline = c == u'\n' || c == u'\r';
        if (newline && c == u'\r' && i + 1 < text.size() && text[i + 1] == u'\n')
            ++i;
        if (quoted) {
            if (c == u'"' && i + 1 < text.size() && text[i + 1] == u'"') {
                cur += u"\"\""_s;
                ++i;
                continue;
            }
            if (c == u'"')
                quoted = false;
            cur += newline ? QChar(u' ') : c;
            continue;
        }
        if (newline) {
            lines << cur;
            cur.clear();
            previous = u'\n';
            start = i + 1;
            continue;
        }
        // guillemet en début de champ : après un début de ligne, une virgule, un point-virgule, une
        // tabulation (et des espaces)
        if (c == u'"' && (previous == u'\n' || previous == u',' || previous == u';' || previous == u'\t'))
            quoted = true;
        cur += c;
        if (!c.isSpace() || c == u'\t')
            previous = c;
    }
    if (quoted) {
        QStringList rest = text.mid(start).contains(u'\n') ? text.mid(start).split(u'\n') : text.mid(start).split(u'\r');
        for (QString &l : rest)
            if (l.endsWith(u'\r'))
                l.chop(1);
        lines << rest;
    } else {
        lines << cur;
    }
    if (collage) {
        // Le tableur termine chaque rangée, y compris la dernière, par un
        // retour à la ligne. Les autres rangées vides font partie de la sélection.
        if (!lines.isEmpty() && lines.back().isEmpty())
            lines.removeLast();
    } else {
        while (!lines.isEmpty() && lines.back().trimmed().isEmpty())
            lines.removeLast();
    }
    return lines;
}

QStringList lignes_texte(const QString &raw)
{
    return decoupe_texte(raw, false);
}

QStringList decoupe_ligne(const QString &line, QChar separator)
{
    if (separator == SPACES) {
        QStringList out;
        for (const QString &c : line.split(QRegularExpression(u"\\s+"_s), Qt::SkipEmptyParts))
            out << retire_guillemets(c);
        return out.isEmpty() ? QStringList{QString()} : out;
    }
    // Les grands fichiers de mesures contiennent surtout des lignes numériques.
    // Seules les lignes avec guillemets nécessitent une lecture caractère par caractère.
    if (!line.contains(u'"')) {
        QStringList cellules = line.split(separator, Qt::KeepEmptyParts);
        for (QString &cellule : cellules)
            cellule = cellule.trimmed();
        return cellules;
    }
    QStringList out;
    QString cur;
    bool quoted = false;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (quoted) {
            if (c != u'"')
                cur += c;
            else if (i + 1 < line.size() && line[i + 1] == u'"')
                cur += line[++i];
            else
                quoted = false;
        } else if (c == u'"' && cur.trimmed().isEmpty()) {
            quoted = true;
            cur.clear();
        } else if (c == separator) {
            out << cur.trimmed();
            cur.clear();
        } else {
            cur += c;
        }
    }
    out << cur.trimmed();
    return out;
}

std::optional<double> nombre(const QString &cell, Decimal decimal)
{
    if (cell.contains(decimal == Decimal::Comma ? u'.' : u','))
        return std::nullopt;
    return lit_nombre(cell);
}

ReadOptions detecte(const QStringList &lines, Decimal fallback)
{
    ReadOptions o;
    o.separator = detecte_separateur(lines);
    // séparateur décimal : celui des nombres du fichier (la virgule ne peut pas servir deux fois)
    if (o.separator == u',') {
        o.decimal = Decimal::Point;
    } else {
        static const QRegularExpression comma(u"^[+\\-−]?\\d+,\\d+([eE][+\\-−]?\\d+)?$"_s);
        static const QRegularExpression point(u"^[+\\-−]?\\d*\\.\\d+([eE][+\\-−]?\\d+)?$"_s);
        qsizetype commas = 0, points = 0;
        // Détecter le format sur un échantillon, sans dupliquer tout le signal en mémoire.
        const qsizetype echantillon = std::min<qsizetype>(lines.size(), 500);
        for (qsizetype i = 0; i < echantillon; ++i)
            for (const QString &c : decoupe_ligne(lines[i], o.separator)) {
                const bool virgule = c.contains(u',');
                if (!virgule && !c.contains(u'.'))
                    continue;
                const QString t = QString(c).remove(u' ').remove(QChar(0xa0)).remove(QChar(0x202f));
                if (virgule)
                    commas += comma.match(t).hasMatch();
                else
                    points += point.match(t).hasMatch();
            }
        o.decimal = commas > points ? Decimal::Comma : points > commas ? Decimal::Point : fallback;
    }
    // La première mesure peut se trouver au-delà de l'échantillon. Seules les deux
    // dernières lignes non vides qui la précèdent servent à lire les noms et unités.
    int precedente = -1, derniere = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const auto cellules = decoupe_ligne(lines[i], o.separator);
        if (ligne_vide(cellules))
            continue;
        if (!contient_mesure(cellules, o.decimal)) {
            precedente = derniere;
            derniere = i;
            continue;
        }
        o.firstLine = i;
        o.nameLine = derniere;
        if (precedente >= 0) {
            const auto entete = decoupe_ligne(lines[derniere], o.separator);
            const bool unites = std::all_of(entete.begin(), entete.end(), [](const QString &c) {
                return (c.size() <= 8 && !c.contains(u' ')) || c.contains(u'/') || c.contains(u'·');
            });
            if (unites) {
                o.nameLine = precedente;
                o.unitLine = derniere;
            }
        }
        break;
    }
    return o;
}

static Reading lit_tableau(const QStringList &lines, const ReadOptions &o, bool collage)
{
    Reading out;
    const auto cellsOf = [&](int i) { return i >= 0 && i < lines.size() ? decoupe_ligne(lines[i], o.separator) : QStringList(); };
    const QStringList names = cellsOf(o.nameLine), units = cellsOf(o.unitLine);
    std::vector<QStringList> data;
    std::vector<int> widths;
    data.reserve(lines.size());
    widths.reserve(lines.size());
    out.rows.reserve(lines.size());
    for (int i = std::max(0, o.firstLine); i < lines.size(); ++i) {
        if (i == o.nameLine || i == o.unitLine)
            continue;
        QStringList c = decoupe_ligne(lines[i], o.separator);
        const bool empty = ligne_vide(c);
        if (empty && o.skipEmpty) {
            ++out.skipped;
            continue;
        }
        if (!empty)
            widths.push_back(static_cast<int>(c.size()));
        out.rows.push_back(i);
        data.push_back(std::move(c));
    }
    out.usualWidth = plus_frequent(widths);
    qsizetype ncols = names.size();
    for (size_t r = 0; r < data.size(); ++r) {
        ncols = std::max(ncols, data[r].size());
        if (!ligne_vide(data[r]) && data[r].size() != out.usualWidth) {
            if (out.ragged++ == 0)
                out.firstRagged = out.rows[r];
        }
    }
    const Decimal other = o.decimal == Decimal::Comma ? Decimal::Point : Decimal::Comma;
    for (qsizetype j = 0; j < ncols; ++j) {
        auto [rawName, unit] = decoupe_en_tete(names.value(j));
        if (unit.isEmpty())
            unit = retire_crochets(units.value(j));
        const QString nom = collage && rawName.isEmpty() ? QString() : nettoie_nom(rawName, u"c%1"_s.arg(j + 1));
        Column col{nom, unit, {}};
        col.values.reserve(data.size());
        for (size_t r = 0; r < data.size(); ++r) {
            const QString cell = data[r].value(j);
            const auto v = collage ? lit_nombre(cell) : nombre(cell, o.decimal);
            if (!v && !cell.isEmpty()) {
                if (out.badCells++ == 0)
                    out.firstBad = {out.rows[r], static_cast<int>(j), cell};
                if (nombre(cell, other))
                    ++out.otherDecimal;
            }
            col.values.push_back(v.value_or(NAN));
        }
        while (!collage && !col.values.empty() && std::isnan(col.values.back()))
            col.values.pop_back();
        out.columns.push_back(std::move(col));
    }
    return out;
}

Reading lit(const QStringList &lines, const ReadOptions &o)
{
    return lit_tableau(lines, o, false);
}

Reading lit_collage(const QString &text)
{
    const QStringList lines = decoupe_texte(text, true);
    auto options = detecte(lines);
    options.firstLine = std::max(options.nameLine, options.unitLine) + 1;
    if (text.contains(u'\t') && text.trimmed().isEmpty())
        options.separator = u'\t';
    options.skipEmpty = false;
    // Les dimensions du rectangle copié sont conservées, même pour une colonne vide.
    return lit_tableau(lines, options, true);
}

std::pair<QString, QString> decoupe_en_tete(const QString &cell)
{
    const QString c = cell.trimmed();
    const qsizetype i = debut_unite(c);
    if (i > 0)
        return {c.left(i).trimmed(), c.mid(i + 1, c.size() - i - 2).trimmed()};
    const qsizetype k = c.indexOf(u" / "_s);
    if (k >= 0)
        return {c.left(k).trimmed(), c.mid(k + 3).trimmed()};
    return {c, QString()};
}

QString nettoie_nom(const QString &raw, const QString &fallback)
{
    QString s;
    for (QChar c : raw.trimmed()) {
        if (c.isLetterOrNumber() || c == u'_')
            s += c;
        else if (c == u' ' || c == u'-' || c == u'.')
            s += u'_';
    }
    while (s.contains(u"__"_s))
        s.replace(u"__"_s, u"_"_s);
    while (s.startsWith(u'_'))
        s.remove(0, 1);
    while (s.endsWith(u'_'))
        s.chop(1);
    if (s.isEmpty())
        return fallback;
    if (s[0].isDigit())
        return u"g_"_s + s;
    return s;
}

std::optional<Parsed> analyse(const QString &text, QString *error)
{
    const QStringList lines = lignes_texte(text);
    if (lines.isEmpty()) {
        if (error)
            *error = u"aucune donnée"_s;
        return std::nullopt;
    }
    // copier-coller : les rangées sans valeur gardent leur place
    ReadOptions o = detecte(lines);
    o.skipEmpty = false;
    Reading r = lit(lines, o);
    Parsed out;
    out.ignored = r.badCells;
    // colonnes sans aucune valeur numérique (commentaires…) : ignorées
    for (Column &c : r.columns)
        if (!c.values.empty())
            out.columns.push_back(std::move(c));
    if (out.columns.empty()) {
        if (error)
            *error = u"aucune valeur numérique trouvée"_s;
        return std::nullopt;
    }
    return out;
}

std::vector<QId> importe(Document &doc, const Parsed &parsed)
{
    std::vector<QId> ids;
    for (const auto &c : parsed.columns) {
        if (auto id = doc.ajoute_experimentale(doc.nom_unique(c.name), c.unit, c.values))
            ids.push_back(*id);
    }
    return ids;
}

QString texte_export(const Document &doc, const std::vector<QId> &ids, ExportOptions opts,
                     std::optional<size_t> limiteLignes, size_t *totalLignes)
{
    std::vector<const Grandeur *> qs;
    for (QId id : ids) {
        if (const Grandeur *q = doc.obtient(id))
            qs.push_back(q);
    }
    const QString sep(opts.separator);
    QStringList header, units;
    size_t n = 0;
    for (const Grandeur *q : qs) {
        switch (opts.header) {
        case ExportOptions::Header::NameUnit: header << (q->unit.isEmpty() ? q->name : u"%1 (%2)"_s.arg(q->name, q->unit)); break;
        case ExportOptions::Header::TwoLines:
            header << q->name;
            units << q->unit;
            break;
        case ExportOptions::Header::NameOnly: header << q->name; break;
        }
        n = std::max(n, q->values.size());
    }
    // un nom ou une unité qui contient le séparateur (« V, crête »), un guillemet ou un saut de ligne :
    // entre guillemets, comme le veut le format CSV
    const auto field = [&sep](const QString &f) {
        if (!f.contains(sep) && !f.contains(u'"') && !f.contains(u'\n') && !f.contains(u'\r'))
            return f;
        QString q = f;
        q.replace(u'"', u"\"\""_s);
        return u'"' + q + u'"';
    };
    for (QString &h : header)
        h = field(h);
    for (QString &u : units)
        u = field(u);
    const size_t entetes = opts.header == ExportOptions::Header::TwoLines ? 2 : 1;
    const size_t total = entetes + n;
    if (totalLignes)
        *totalLignes = total;
    const size_t lignes = std::min(limiteLignes.value_or(total), total);
    if (lignes == 0)
        return {};
    QString out = header.join(sep) + u"\r\n"_s;
    if (entetes == 2 && lignes >= 2)
        out += units.join(sep) + u"\r\n"_s;
    for (size_t i = 0; i + entetes < lignes; ++i) {
        QStringList row;
        for (const Grandeur *q : qs)
            row << texte_nombre(q->valeur(i), opts.decimalComma);
        out += row.join(sep) + u"\r\n"_s;
    }
    return out;
}

QByteArray encode_texte(const QString &text, Encoding encoding)
{
    switch (encoding) {
    case Encoding::Utf8Bom: return QByteArray("\xEF\xBB\xBF") + text.toUtf8();
    case Encoding::Utf8: return text.toUtf8();
    case Encoding::Windows1252: break;
    }
    // Windows-1252 : Latin-1, plus les caractères propres des octets 0x80 à 0x9F ; le reste devient « ? »
    static const char16_t high[32] = {u'€', 0, u'‚', u'ƒ', u'„', u'…', u'†', u'‡', u'ˆ', u'‰', u'Š', u'‹', u'Œ', 0, u'Ž', 0,
                                      0, u'‘', u'’', u'“', u'”', u'•', u'–', u'—', u'˜', u'™', u'š', u'›', u'œ', 0, u'ž', u'Ÿ'};
    QByteArray out;
    out.reserve(text.size());
    for (QChar c : text) {
        const char16_t u = c.unicode();
        char b = '?';
        if (u < 0x80 || (u >= 0xa0 && u <= 0xff)) {
            b = static_cast<char>(u);
        } else {
            for (int k = 0; k < 32; ++k)
                if (high[k] && high[k] == u)
                    b = static_cast<char>(0x80 + k);
        }
        out += b;
    }
    return out;
}

QString decode_texte(const QByteArray &bytes)
{
    auto utf8 = QStringDecoder(QStringDecoder::Utf8);
    QString s = utf8(bytes);
    if (!utf8.hasError())
        return s;
    // Windows-1252 : les octets 0x80 à 0x9F ont des caractères propres
    static const char16_t high[32] = {u'€', 0x81, u'‚', u'ƒ', u'„', u'…', u'†', u'‡', u'ˆ', u'‰', u'Š', u'‹', u'Œ', 0x8d, u'Ž', 0x8f,
                                      0x90, u'‘', u'’', u'“', u'”', u'•', u'–', u'—', u'˜', u'™', u'š', u'›', u'œ', 0x9d, u'ž', u'Ÿ'};
    QString out;
    out.reserve(bytes.size());
    for (char ch : bytes) {
        const auto b = static_cast<unsigned char>(ch);
        out += (b >= 0x80 && b <= 0x9f) ? QChar(high[b - 0x80]) : QChar(b);
    }
    return out;
}

} // namespace csv
