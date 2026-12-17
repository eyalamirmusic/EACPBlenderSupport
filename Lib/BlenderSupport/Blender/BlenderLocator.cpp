#include "BlenderLocator.h"

#include <eacp/Core/Utils/Environment.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Strings.h>

#include <algorithm>
#include <cstdint>

namespace BlenderSupport
{
namespace Files = eacp::Files;
namespace Strings = eacp::Strings;

namespace
{
#if defined(_WIN32)
constexpr char searchPathSeparator = ';';
constexpr std::string_view executableName = "blender.exe";
#else
constexpr char searchPathSeparator = ':';
constexpr std::string_view executableName = "blender";
#endif

// Blender.app stands for the executable inside it, so a user can name the
// bundle they see in Finder.
FilePath executableFor(const FilePath& path)
{
    if (path.hasExtension("app") && Files::isDirectory(path))
        return path / "Contents" / "MacOS" / "Blender";

    return path;
}

std::optional<FilePath> existing(const FilePath& path)
{
    auto executable = executableFor(path);

    if (Files::isFile(executable))
        return executable;

    return std::nullopt;
}

Vector<std::uint64_t> versionNumbers(std::string_view name)
{
    auto numbers = Vector<std::uint64_t> {};
    auto inNumber = false;

    for (auto c: name)
    {
        if (!Strings::isAsciiDigit(c))
        {
            inNumber = false;
            continue;
        }

        if (!inNumber)
            numbers.add(0);

        numbers.back() = numbers.back() * 10 + static_cast<std::uint64_t>(c - '0');
        inNumber = true;
    }

    return numbers;
}

bool isNewerVersion(const FilePath& a, const FilePath& b)
{
    auto first = versionNumbers(a.str());
    auto second = versionNumbers(b.str());
    return std::lexicographical_compare(
        second.begin(), second.end(), first.begin(), first.end());
}

// Every entry of a folder whose name matches the pattern, then the executable
// at `inside` beneath each, newest version first.
[[maybe_unused]] Vector<FilePath> versionedInstalls(const FilePath& folder,
                                                    std::string_view pattern,
                                                    std::string_view inside)
{
    auto installs = Vector<FilePath> {};

    if (!Files::isDirectory(folder))
        return installs;

    for (const auto& entry: Files::listDirectory(folder))
        if (Files::matchesWildcard(entry.path.fileName(), pattern))
            installs.add(inside.empty() ? entry.path : entry.path / inside);

    std::sort(installs.begin(), installs.end(), isNewerVersion);
    return installs;
}

std::optional<FilePath> onSearchPath()
{
    for (const auto& folder:
         Strings::split(eacp::getEnvValue("PATH"), searchPathSeparator))
    {
        if (folder.empty())
            continue;

        if (auto found = existing(FilePath {folder} / executableName))
            return found;
    }

    return std::nullopt;
}
} // namespace

Vector<FilePath> standardBlenderLocations()
{
    auto locations = Vector<FilePath> {};

#if defined(__APPLE__)
    for (const auto& applications:
         {FilePath {"/Applications"}, FilePath::homeDirectory() / "Applications"})
    {
        locations.add(applications / "Blender.app");
        locations.addFrom(versionedInstalls(applications, "Blender*.app", {}));
    }
#elif defined(_WIN32)
    auto programFiles = eacp::getEnv("ProgramFiles").value_or("C:/Program Files");
    locations.addFrom(versionedInstalls(
        FilePath {programFiles} / "Blender Foundation", "Blender*", "blender.exe"));
    locations.add(FilePath {"C:/Program Files (x86)/Steam/steamapps/common/Blender"}
                  / "blender.exe");
#elif !defined(__ANDROID__)
    locations.add("/usr/bin/blender");
    locations.add("/usr/local/bin/blender");
    locations.add("/snap/bin/blender");
    locations.add(FilePath::homeDirectory() / ".local/share/flatpak/exports/bin"
                  / "org.blender.Blender");
    locations.add("/var/lib/flatpak/exports/bin/org.blender.Blender");
    locations.addFrom(versionedInstalls("/opt", "blender*", "blender"));
#endif

    return locations;
}

std::optional<FilePath> findBlender(const BlenderSearch& search)
{
    if (!search.explicitPath.empty())
        return existing(search.explicitPath);

    if (search.useEnvironment)
        if (auto named = eacp::getEnv(blenderPathVariable); named && !named->empty())
            return existing(FilePath {*named});

    if (search.useSearchPath)
        if (auto found = onSearchPath())
            return found;

    if (search.useStandardLocations)
        for (const auto& location: standardBlenderLocations())
            if (auto found = existing(location))
                return found;

    return std::nullopt;
}

std::string blenderNotFoundMessage(const BlenderSearch& search)
{
    if (!search.explicitPath.empty())
        return Strings::format("Blender not found at {}", search.explicitPath.str());

    if (search.useEnvironment)
        if (auto named = eacp::getEnv(blenderPathVariable); named && !named->empty())
            return Strings::format(
                "Blender not found at {} (from {})", *named, blenderPathVariable);

    return Strings::format(
        "Blender not found. Opening a .blend needs Blender: install it, put "
        "`blender` on PATH, or set {} to its executable",
        blenderPathVariable);
}
} // namespace BlenderSupport
