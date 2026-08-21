#pragma once

#include <QString>

// ---------------------------------------------------------------------------
// A parsed .NET version, e.g. "10.0.400" or "11.0.100-preview.7.26381.103".
//
// String comparison gets this wrong in both directions - "10.0" sorts below
// "9.0", and "10.0.0" sorts below "10.0.0-preview.1" - so every ordering and
// equality test in the app goes through this type instead.
// ---------------------------------------------------------------------------
class DotnetVersion
{
public:
    DotnetVersion() = default;
    explicit DotnetVersion(const QString& text);

    [[nodiscard]] bool isValid() const { return m_valid; }
    [[nodiscard]] QString toString() const { return m_text; }

    [[nodiscard]] int major() const { return m_major; }
    [[nodiscard]] int minor() const { return m_minor; }
    [[nodiscard]] int patch() const { return m_patch; }

    // A pre-release build: anything carrying a "-preview", "-rc" or "-alpha"
    // style suffix.
    [[nodiscard]] bool isPrerelease() const { return m_prerelease.isEmpty() == false; }
    [[nodiscard]] QString prereleaseTag() const { return m_prerelease; }

    // "10.0" for any 10.0.x - the key that ties a version to its release
    // channel in the .NET release metadata.
    [[nodiscard]] QString channelKey() const;

    // SDK versions encode a feature band in the hundreds digit of the patch:
    // 10.0.400 is band 4. Returns -1 for a runtime version, where the patch
    // number carries no band.
    [[nodiscard]] int featureBand() const;

    // Semantic ordering, with a pre-release sorting below its own release
    // (10.0.0-preview.7 < 10.0.0) as semver requires.
    [[nodiscard]] int compare(const DotnetVersion& other) const;

    bool operator==(const DotnetVersion& other) const { return compare(other) == 0; }
    bool operator<(const DotnetVersion& other) const { return compare(other) < 0; }
    bool operator>(const DotnetVersion& other) const { return compare(other) > 0; }
    bool operator<=(const DotnetVersion& other) const { return compare(other) <= 0; }
    bool operator>=(const DotnetVersion& other) const { return compare(other) >= 0; }

private:
    QString m_text;
    QString m_prerelease;
    int m_major = 0;
    int m_minor = 0;
    int m_patch = 0;
    bool m_valid = false;
};
