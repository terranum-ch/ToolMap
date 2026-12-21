# Changelog
All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Adding anonymous usage statistics and crash reports, both can be disabled in the preferences (see #537)
- Adding a menu (Help > Generate crash...) to check the crash reports (see #537)
- Displaying the version of ToolMap in the status bar

### Changed

- Crash reports are now sent with Sentry, the previous crash report dialog was removed (see #537)
- Building with Conan 2: wxWidgets 3.3.4 and GDAL 3.13.3 from conancenter, MariaDB embedded 11.4.14 and
  wxPdfDocument 1.4.0 from the terranum-conan GitLab registries. ToolMap is now compiled in C++20 (needed by GDAL).

### Fixed

- Fixing symbology of shapefile layers when the rule values contain single quotes.

## [4.1.2875 - 2025-08-05] - CHIASSO

### Added

- Adding a frame to select WMS layers (defaulting to swisstopo WMS server) (see #514)
- Update proxy usage to allow for system proxy (see #395)
- Implementing a proxy automatic configuration (PAC) support (see #395)

### Changed

- Bumping GDAL to 3.10.3
- Bumping wxWidgets to 3.3.0
- Bumping mariadb to 10.6.22
- Updating CPack file and defaulting to install for all users
- Removing installer shortcuts to Desktop and Uninstaller
- Moving the proxy definition to its own tab

### Fixed

- Adding support for dark mode on Windows (see #494)
- Snapping to nearest point (see #497)
- Fixing issue with backup restoration (see #491)


## [4.0.2800 - 2024-10-29] - MORCOTE

### Changed

- Bumping GDAL to 3.8.3
- Bumping wxWidgets to 3.2.5
- Bumping proj to 9.3.1
- Updating deprecated curl code.
- Adding some unit tests.

### Fixed

- Fixing crash when moving a label point (see #502).
- Fixing issues with special characters in object kinds (see #510).


## [4.0.2734 - 2023-10-27] - ANDERMATT

### Added

- Changing multiple symbology for shape file layers has been added (see #498)

### Changed

- Bumping GDAL to 3.7.0
- Bumping wxWidgets to 3.2.2.1
- Bumping libtiff to 4.6.0
- Bumping proj to 9.3.0

### Fixed

- Fixing new issue with new projects under Windows.
- Fixing snapping to the nearest point (see #497).


## [4.0.2691 - 2022-12-20] - NUGLAR

### Added

- Adding code coverage (see #478)
- Using conan for the build system (see #466)

### Changed

- New application logo (see #486)
- Using SVG for toolbar's icon instead of bitmaps (see #487)
- Complete redesign of the table of contents to allow layers grouping (see #477, #178, #467)
- Improving the crash report email, adding the Toolmap's version (see #483)
- Moving from MySQL 5.6.51 to MariaDB 10.6.10 (see #471)
- Bumping GDAL to 3.5.2
- Bumping wxWidgets to 3.2.1
- Moving to gtest for unit testing (see #472)
- Moving ToolbasView to a separate project

### Fixed

- Symbology isn't duplicated anymore (see #461)
- Correcting database type from MULTIPOINT to POINT (MySQL bug)

### Removed

- Merge the "components" window into the "about" window (see #488)



