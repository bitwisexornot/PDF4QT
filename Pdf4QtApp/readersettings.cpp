// readersettings.cpp | Pdf4QtApp/readersettings.cpp | rev 1.10.0
#include "readersettings.h"

#include "toml.h"

#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSaveFile>

#include <cstdlib>
#include <memory>
#include <utility>

namespace pdf
{
namespace
{

using Values = QMap<QByteArray, QByteArray>;
constexpr qint64 maxBytes = 64 * 1024;
constexpr const char* layouts[] = { "single", "continuous", "facing" };
constexpr const char* zooms[] = { "width", "height", "page", "percent" };
constexpr const char* filters[] = {
    "none", "box", "fast_guided", "fast_bilateral", "permutohedral_bilateral",
    "propagated", "contrast_adaptive_sharpening", "domain_transform_sharpening"
};
constexpr const char* strengths[] = { "low", "medium", "high" };

Values values(const ReaderSettings& s)
{
    const auto quoted = [](const char* name) { return '"' + QByteArray(name) + '"'; };
    return {
        { "maximized", s.maximized ? "true" : "false" },
        { "full_screen", s.fullScreen ? "true" : "false" },
        { "show_contents", s.showContents ? "true" : "false" },
        { "rotation_degrees", QByteArray::number(s.rotationDegrees) },
        { "layout", quoted(layouts[int(s.layout)]) },
        { "first_page_on_right", s.right ? "true" : "false" },
        { "auto_crop_pages", s.autoCrop ? "true" : "false" },
        { "select_text", s.selectText ? "true" : "false" },
        { "zoom", quoted(zooms[int(s.zoom)]) },
        { "zoom_percent", QByteArray::number(s.zoomPercent) },
        { "filter", quoted(filters[int(s.filter.type)]) },
        { "strength", quoted(strengths[int(s.filter.strength)]) }
    };
}

// toml-c validates the document and decodes the values. Unknown keys or
// unsupported structures can still be read, but must never be overwritten.
bool parse(QByteArray bytes, ReaderSettings& out)
{
    if (bytes.size() > maxBytes || bytes.contains('\0'))
        return false;
    char error[256] = {};
    using Table = std::unique_ptr<toml_table_t, decltype(&toml_free)>;
    Table root(toml_parse(bytes.data(), error, sizeof(error)), toml_free);
    if (!root)
        return false;

    bool valid = root->narr == 0 && root->ntbl == 0;
    Values present;
    const Values known = values(out);
    for (int i = 0; i < root->nkval; ++i)
    {
        const auto* pair = root->kval[i];
        const QByteArray key(pair->key, pair->keylen);
        valid &= known.contains(key);
        present.insert(key, pair->val);
    }
    const auto boolean = [&](const char* key, bool& field)
    {
        if (!present.contains(key))
            return;
        const auto value = toml_table_bool(root.get(), key);
        if (value.ok)
            field = value.u.b;
        else
            valid = false;
    };
    const auto choice = [&]<typename Enum, size_t N>(const char* key, Enum& field, const char* const (&names)[N])
    {
        if (!present.contains(key))
            return;
        const auto value = toml_table_string(root.get(), key);
        if (value.ok)
        {
            const QByteArray text(value.u.s, value.u.sl);
            std::free(value.u.s);
            for (size_t i = 0; i < N; ++i)
            {
                if (text == names[i])
                {
                    field = static_cast<Enum>(i);
                    return;
                }
            }
        }
        valid = false;
    };
    boolean("maximized", out.maximized);
    boolean("full_screen", out.fullScreen);
    boolean("show_contents", out.showContents);
    boolean("first_page_on_right", out.right);
    boolean("auto_crop_pages", out.autoCrop);
    boolean("select_text", out.selectText);
    choice("layout", out.layout, layouts);
    choice("zoom", out.zoom, zooms);
    choice("filter", out.filter.type, filters);
    choice("strength", out.filter.strength, strengths);
    if (present.contains("rotation_degrees"))
    {
        const auto rotation = toml_table_int(root.get(), "rotation_degrees");
        if (rotation.ok && rotation.u.i >= 0 && rotation.u.i <= 270 && rotation.u.i % 90 == 0)
            out.rotationDegrees = int(rotation.u.i);
        else
            valid = false;
    }
    if (present.contains("zoom_percent"))
    {
        const auto percent = toml_table_int(root.get(), "zoom_percent");
        if (percent.ok && percent.u.i >= 8 && percent.u.i <= 6400)
            out.zoomPercent = int(percent.u.i);
        else
            valid = false;
    }
    return valid;
}

// Update only simple scalar assignments. Keep comments, indentation and line
// endings, and reparse the result before replacing the original file.
QByteArray update(const QByteArray& source, Values remaining)
{
    QByteArray result;
    for (const auto& line : source.split('\n'))
    {
        if (line.trimmed().isEmpty() || line.trimmed().startsWith('#'))
        {
            result += line + '\n';
            continue;
        }
        const auto equal = line.indexOf('=');
        const auto key = line.left(equal).trimmed();
        if (equal < 0 || !remaining.contains(key))
            return {};
        const auto comment = line.indexOf('#', equal + 1);
        const auto old = line.mid(equal + 1, comment < 0 ? -1 : comment - equal - 1).trimmed();
        if (old.isEmpty())
            return {};
        const auto start = line.indexOf(old, equal + 1);
        result += line.left(start) + remaining.take(key) + line.mid(start + old.size()) + '\n';
    }
    result.chop(1);
    const QByteArray newline = source.contains("\r\n") ? "\r\n" : "\n";
    if (!result.isEmpty() && !result.endsWith('\n'))
        result += newline;
    // Give newly introduced options the same help text and ordering as
    // a fresh installation, leaving existing comments and values in place.
    if (!remaining.isEmpty())
    {
        QFile defaults(QStringLiteral(":/reader/settings.toml"));
        if (!defaults.open(QIODevice::ReadOnly))
            return {};
        QByteArray comment;
        while (!defaults.atEnd())
        {
            const auto line = defaults.readLine().trimmed();
            if (line.startsWith('#'))
            {
                comment += line + newline;
                continue;
            }
            const auto key = line.left(line.indexOf('=')).trimmed();
            if (remaining.contains(key))
                result += newline + comment + key + " = " + remaining.take(key) + newline;
            comment.clear();
        }
        if (!remaining.isEmpty())
            return {};
    }
    return result;
}

} // namespace

ReaderSettingsFile::ReaderSettingsFile(QString path) :
    m_path(std::move(path)), m_exists(QFileInfo::exists(m_path))
{
    QFile file(m_exists ? m_path : QStringLiteral(":/reader/settings.toml"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    m_original = file.read(maxBytes + 1);
    m_canSave = file.error() == QFile::NoError && parse(m_original, m_settings);
}

bool ReaderSettingsFile::save(const ReaderSettings& current) const
{
    if (!m_canSave)
        return false;
    if (m_exists && current == m_settings)
        return true;

    const QByteArray data = update(m_original, values(current));
    ReaderSettings check;
    if (data.isEmpty() || !parse(data, check) || check != current)
        return false;

    // A second instance or text editor may have changed the settings.
    const QFileInfo info(m_path);
    if (info.isSymLink() || info.exists() != m_exists)
        return false;
    if (m_exists)
    {
        QFile file(m_path);
        if (!info.isWritable() || !file.open(QIODevice::ReadOnly) ||
            file.read(maxBytes + 1) != m_original || file.error() != QFile::NoError)
            return false;
    }

    QSaveFile file(m_path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

} // namespace pdf
