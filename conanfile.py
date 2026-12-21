import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain
from conan.tools.files import copy

required_conan_version = ">=2.0"


class Toolmap(ConanFile):
    name = "toolmap"
    settings = "os", "compiler", "build_type", "arch"

    options = {
        "unit_test": [True, False],
        "code_coverage": [True, False],
    }
    default_options = {
        "unit_test": False,
        "code_coverage": False,
    }

    # The default options of the dependencies are kept on purpose: these are the
    # configurations for which conancenter and the terranum-conan GitLab
    # registries publish binaries (static libraries, Release).

    @property
    def _with_tests(self):
        # code coverage needs the unit tests. The option itself cannot be
        # changed in configure(): Conan 2 refuses to modify an option of the
        # consumer once options were given on the command line or in a profile.
        return bool(self.options.unit_test) or bool(self.options.code_coverage)

    def requirements(self):
        # wxpdfdocument asks for wxwidgets/3.3.3: force 3.3.4 for the whole graph.
        self.requires("wxwidgets/3.3.4", force=True)
        self.requires("mariadb-embedded/11.4.14@terranum-conan/stable")
        self.requires("wxpdfdocument/1.5.0@terranum-conan/stable")
        self.requires("gdal/3.13.3")
        # GEOS and PROJ are also used directly: same versions as gdal/3.13.3.
        self.requires("geos/3.12.0")
        self.requires("proj/9.3.1")
        # libcurl is used directly (update checker, crash report, WMS) and must
        # be the one GDAL and wxWidgets use. Pinned to the version the
        # conancenter binaries of gdal, proj and wxwidgets were built with.
        self.requires("libcurl/8.23.0", force=True)
        # wxWidgets (and glib on Linux) from conancenter are built with
        # pcre2/10.42 while mariadb-embedded asks for pcre2/10.49: aligning on
        # 10.42 keeps the conancenter binaries usable (only mariadb-embedded
        # has to be built, until its recipe accepts pcre2/10.42).
        self.requires("pcre2/10.42", override=True)

        # Crash reporting, crashpad backend (crashpad_handler is part of this package).
        # The ConanCenter binaries of sentry-native are built with zlib/1.3 while wxWidgets
        # and GDAL use zlib/1.4: sentry-native (and libunwind on Linux) are built from
        # sources with --build=missing.
        self.requires("sentry-native/0.16.8")

        if self.settings.os == "Linux":
            # Versions (and gtk recipe revision) used by the conancenter
            # binaries of wxwidgets/3.3.4: newer ones would rebuild gtk and wx.
            self.requires("gtk/3.24.51#aeb1ddb4060af7179dd61c5070d829a4", override=True)
            self.requires("pango/1.57.0", override=True)
            self.requires("wayland/1.24.0", override=True)
        if self._with_tests:
            self.requires("gtest/1.18.0")

    def configure(self):
        # Boost.Cobalt is enabled by default with C++20, but the conancenter
        # binaries of boost (needed by arrow, needed by gdal) are built without.
        self.options["boost"].without_cobalt = True
        if self.settings.os == "Linux":
            # gdal (zarr v3 codec) and libblkid (from libmount, used by glib)
            # both define a global `crc32c` symbol: linking both as static
            # libraries fails with "multiple definition of `crc32c'". The
            # shared libblkid/libmount export only their blkid_*/mnt_* API, and
            # conancenter publishes this binary without changing glib's id.
            self.options["libmount"].shared = True

    def layout(self):
        # One build folder per configuration (CLion convention):
        # cmake-build-release, cmake-build-debug, cmake-build-relwithdebinfo...
        # The executables and runtime files end up in <build folder>/bin.
        build = f"cmake-build-{str(self.settings.build_type).lower()}"
        self.folders.build = build
        self.folders.generators = os.path.join(build, "conan")

    def generate(self):
        tc = CMakeToolchain(self)
        tc.cache_variables["USE_UNITTEST"] = self._with_tests
        tc.cache_variables["USE_CODECOV"] = bool(self.options.code_coverage)
        tc.generate()
        CMakeDeps(self).generate()
        self._copy_runtime_files()

    def _copy_runtime_files(self):
        """Replaces the Conan 1 imports(): copies the files needed at runtime
        into the build folder (shared libraries, MariaDB error messages, PROJ
        data, web layer definitions and SSL certificates)."""
        bld = self.build_folder
        is_macos = self.settings.os == "Macos"
        bundle = os.path.join(bld, "bin", "ToolMap.app", "Contents")

        # shared libraries (only if some dependencies are built as shared)
        for dep in self.dependencies.host.values():
            if not dep.options.get_safe("shared"):
                continue
            for bindir in dep.cpp_info.bindirs:
                copy(self, "*.dll", bindir, os.path.join(bld, "bin"), keep_path=False)
            for libdir in dep.cpp_info.libdirs:
                copy(self, "*.dylib", libdir, os.path.join(bld, "bin"), keep_path=False)
                if self.settings.os == "Linux":
                    copy(self, "*.so*", libdir, os.path.join(bld, "bin"), keep_path=False)

        # crashpad_handler: Sentry searches it next to the executable and doesn't
        # start without it (crashpad_wer.dll: additional module on Windows)
        exe_dir = os.path.join(bundle, "MacOS") if is_macos else os.path.join(bld, "bin")
        for bindir in self.dependencies["sentry-native"].cpp_info.bindirs:
            copy(self, "crashpad_*", bindir, exe_dir, keep_path=False)

        # MariaDB error messages
        mariadb = self.dependencies["mariadb-embedded"].package_folder
        errmsg_src = os.path.join(mariadb, "share", "english")
        if is_macos:
            copy(self, "errmsg.sys", errmsg_src, os.path.join(bundle, "mysql"))
            if self._with_tests:
                copy(self, "errmsg.sys", errmsg_src, os.path.join(bld, "mysql"))
        else:
            copy(self, "errmsg.sys", errmsg_src, os.path.join(bld, "share", "mysql"))

        # PROJ data (proj.db, ...)
        proj_res = os.path.join(self.dependencies["proj"].package_folder, "res")
        if is_macos:
            copy(self, "*", proj_res, os.path.join(bundle, "share", "proj"))
            if self._with_tests:
                copy(self, "*", proj_res, os.path.join(bld, "bin"))
        else:
            copy(self, "*", proj_res, os.path.join(bld, "share", "proj"))
            if self.settings.os == "Linux":
                copy(self, "proj.db", proj_res, os.path.join(bld, "bin"))

        # web layer definitions and SSL certificates for the web layers
        web = os.path.join(self.source_folder, "resources", "web")
        certs = os.path.join(self.source_folder, "resources", "certs")
        if is_macos:
            copy(self, "*.xml", web, os.path.join(bundle, "share", "toolmap"))
            copy(self, "*.pem", certs, os.path.join(bundle, "share", "certs"))
            if self._with_tests:
                copy(self, "*.pem", certs, os.path.join(bld, "share", "certs"))
        else:
            copy(self, "*.xml", web, os.path.join(bld, "share", "toolmap"))
            copy(self, "*.pem", certs, os.path.join(bld, "share", "certs"))

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()
        if self.settings.os == "Macos":
            # fixup_bundle(): copies the dylibs into the application bundle. Not
            # cmake.install(), whose --prefix would be the source folder: the
            # prefix is set to the build folder in CMakeLists.txt.
            self.run(f'cmake --install "{self.build_folder}"')
