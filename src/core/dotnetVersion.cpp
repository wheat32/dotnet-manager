#include "dotnetVersion.h"

#include <QStringList>

namespace
{
constexpr int SDK_FEATURE_BAND_DIVISOR = 100;
// An SDK patch is always three digits (x.y.znn); anything shorter is a
// runtime version, which has no feature band to extract.
constexpr int SDK_PATCH_MINIMUM = 100;

// Compares one dot-separated pre-release identifier. Semver orders numeric
// identifiers below alphanumeric ones and compares numbers as numbers, so
// "preview.10" must sort above "preview.9".
int compareIdentifier(const QString& left, const QString& right)
{
    bool leftIsNumber  = false;
    bool rightIsNumber = false;
    const int leftValue  = left.toInt(&leftIsNumber);
    const int rightValue = right.toInt(&rightIsNumber);

    if (leftIsNumber && rightIsNumber)
    {
        if (leftValue != rightValue) return leftValue < rightValue ? -1 : 1;
        return 0;
    }
    if (leftIsNumber != rightIsNumber)
    {
        return leftIsNumber ? -1 : 1;
    }

    const int textual = QString::compare(left, right);
    if (textual != 0) return textual < 0 ? -1 : 1;
    return 0;
}

int comparePrerelease(const QString& left, const QString& right)
{
    // A version with no pre-release tag outranks one that has it.
    if (left.isEmpty() && right.isEmpty()) return 0;
    if (left.isEmpty()) return 1;
    if (right.isEmpty()) return -1;

    const QStringList leftParts  = left.split(QLatin1Char('.'));
    const QStringList rightParts = right.split(QLatin1Char('.'));
    const qsizetype shared = qMin(leftParts.size(), rightParts.size());

    for (qsizetype i = 0; i < shared; ++i)
    {
        const int result = compareIdentifier(leftParts.at(i), rightParts.at(i));
        if (result != 0)
        {
            return result;
        }
    }

    if (leftParts.size() == rightParts.size()) return 0;
    return leftParts.size() < rightParts.size() ? -1 : 1;
}
} // namespace

DotnetVersion::DotnetVersion(const QString& text) : m_text(text.trimmed())
{
    if (m_text.isEmpty())
    {
        return;
    }

    QString numeric = m_text;

    // Build metadata ("+abc123") is ignored for ordering, exactly as semver
    // specifies, so strip it before anything else.
    const qsizetype plus = numeric.indexOf(QLatin1Char('+'));
    if (plus >= 0)
    {
        numeric.truncate(plus);
    }

    const qsizetype dash = numeric.indexOf(QLatin1Char('-'));
    if (dash >= 0)
    {
        m_prerelease = numeric.mid(dash + 1);
        numeric.truncate(dash);
    }

    const QStringList parts = numeric.split(QLatin1Char('.'));
    if (parts.isEmpty())
    {
        return;
    }

    bool ok = false;
    m_major = parts.value(0).toInt(&ok);
    if (ok == false)
    {
        return;
    }

    if (parts.size() > 1)
    {
        m_minor = parts.value(1).toInt(&ok);
        if (ok == false) return;
    }
    if (parts.size() > 2)
    {
        m_patch = parts.value(2).toInt(&ok);
        if (ok == false) return;
    }

    m_valid = true;
}

QString DotnetVersion::channelKey() const
{
    return QString::number(m_major) + QLatin1Char('.') + QString::number(m_minor);
}

int DotnetVersion::featureBand() const
{
    if (m_patch < SDK_PATCH_MINIMUM)
    {
        return -1;
    }
    return m_patch / SDK_FEATURE_BAND_DIVISOR;
}

int DotnetVersion::compare(const DotnetVersion& other) const
{
    if (m_major != other.m_major) return m_major < other.m_major ? -1 : 1;
    if (m_minor != other.m_minor) return m_minor < other.m_minor ? -1 : 1;
    if (m_patch != other.m_patch) return m_patch < other.m_patch ? -1 : 1;
    return comparePrerelease(m_prerelease, other.m_prerelease);
}
