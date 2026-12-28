# vscp-helper-lib

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![Linux Build](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/build.yml/badge.svg) 
[![macOS Build](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/macos.yml/badge.svg)](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/macos.yml)
[![Raspberry Pi ARM64 Build](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/arm64.yml/badge.svg)](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/arm64.yml)
[![Raspberry Pi ARMHF Build](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/armhf.yml/badge.svg)](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/armhf.yml)
![Windows Build](https://github.com/grodansparadis/vscp-helper-lib/actions/workflows/msbuild.yml/badge.svg)
[![Project Status: Active – The project has reached a stable, usable state and is being actively developed.](https://www.repostatus.org/badges/latest/active.svg)](https://www.repostatus.org/#active)

![VSCP Helper Library](./docs/images/libvscphelper.jpeg)

**Documentation:** <https://grodansparadis.github.io/vscp-helper-lib/>


Helper functionality for [VSCP](https://www.vscp.org), packaged as a shared library.

**Available on**: Linux, Raspberry Pi, Windows, and macOS

- Full documentation is available [here](https://docs.vscp.org/#vscphelper).
- The Python wrapper is available [here](https://github.com/grodansparadis/pyvscp).
- The Node.js wrapper is available [here](https://github.com/grodansparadis/node-vscp-helper).

## TLS connections

Use an `stcp://host:port` endpoint to connect to a TLS-enabled VSCP daemon.
The library verifies the server certificate and hostname by default. For a
private CA or mutual TLS, call
[`vscphlp_setTLSOptions`](docs/vscphlp_tls.md#vscphlp_settlsoptions) before
opening the session to supply a CA file/directory, client certificate, private
key, and optional key passphrase. Settings are per session; no TLS environment
variables are needed. OpenSSL's default trust locations and `SSL_CERT_FILE` /
`SSL_CERT_DIR` remain available when no explicit CA locations are supplied.

See the [TLS connection guide](docs/tls.md) for examples, certificate setup,
mutual TLS, transport-mode selection, and troubleshooting.

## Binary VSCP link protocol

After connecting and authenticating, call `vscphlp_doCmdBinary` to negotiate
binary mode. `vscphlp_sendBinaryFrame` and `vscphlp_receiveBinaryFrame` transfer
raw frames over the same TCP or TLS connection. Release each received
allocation with `vscphlp_freeBinaryFrame`.
See [binary link frames](docs/binary_link.md) for ownership, timeouts,
existing event API behavior, and C/C++ and Python examples.

For authenticated frame encryption, configure `vscphlp_setBinarySecurity`
before binary negotiation. It enables strict version-1 framing with
AES-128/192/256-CBC and HMAC-SHA-256 (128-bit tags) over TCP or TLS.
Standalone `vscphlp_encryptFrameV1` / `vscphlp_decryptFrameV1` helpers are also
exported. See [frame security](docs/frame_security.md) for keys, limits, and
examples. Legacy framing remains the default.

## Logging

`vscphlp_configureLogging` routes underlying TCP/TLS and helper diagnostics to
stderr, rotating files, or both, with independent severity thresholds.
Configuration is thread-safe and library-wide; the application's spdlog
logger is untouched. Existing stderr diagnostics remain the default.
Use `vscphlp_disableLogging` to silence library diagnostics.
See [logging](docs/logging.md) for C examples, limits, flushing, and errors.

## Library versioning

The library version has the form `major.minor.revision.patch`. Set
`VSCP_HELPER_LIB_VERSION_REVISION` in [`src/libversion.h`](src/libversion.h) to
a decimal value from 0 through 255 without leading zeros, then run
`python3 tools/update_libversion.py` to synchronize the version string. The
patch is the Git first-parent commit count and can exceed 255. When the
repository's pre-commit hook is enabled, it synchronizes the version
automatically for the pending commit. Run
`python3 tools/update_docs_metadata.py` afterward to refresh the documentation
metadata locally. Applications can query the loaded library's version with
[`vscphlp_getVersionString`](docs/vscphlp_getversionstring.md), without opening
a session.

Windows numeric version resources limit each component to 65535; CMake
rejects a larger patch on Windows rather than truncating it.

Mach-O stores only three version components. To preserve compatibility with
older macOS builds, the binary's compatibility and current versions use the
larger of the manual revision and the legacy patch, with the latter capped at
255. Package and pkg-config metadata retain the full four-part version.

## How to install on Linux

Download the latest Debian packages for your system from this repository's
Releases page. If you only need to run an application that uses the library,
install the runtime package. If you are developing an application, install
both the runtime and development packages; the development package includes
the header files.

```bash
sudo apt install ./libvscphelper14_14.0.0-1_amd64.deb
sudo apt install ./libvscphelper14-dev_14.0.0-1_amd64.deb
```

These are example filenames; use the package files downloaded for your system.

If `apt` reports that the local package could not be accessed by the `_apt`
user, this is a known warning for local `.deb` files. You can ignore it if
the installation succeeds. Otherwise, install the packages with `dpkg`:

```bash
sudo dpkg -i ./libvscphelper14_14.0.0-1_amd64.deb
sudo dpkg -i ./libvscphelper14-dev_14.0.0-1_amd64.deb
```

## How to install on Windows

Run the Windows installation script available on this repository's Releases
page.

## How to build on Linux

The VSCP helper library uses CMake 3.14 or later and requires the OpenSSL
development files. On Debian or Ubuntu, install them before configuring:

```bash
sudo apt-get install libssl-dev
```

```bash
git clone https://github.com/grodansparadis/vscp-helper-lib.git
cd vscp-helper-lib
cmake -S . -B build
cmake --build build
sudo cmake --build build --target install
```

Third-party code (the [VSCP main project](https://github.com/grodansparadis/vscp),
[spdlog](https://github.com/gabime/spdlog), and
[nlohmann/json](https://github.com/nlohmann/json)) is downloaded automatically
by CMake when the project is configured. No submodules or separate clones are
needed. Pinned versions are listed in
[`cmake/VscpHelperDependencies.cmake`](cmake/VscpHelperDependencies.cmake). To
use a local VSCP checkout, pass
`-DFETCHCONTENT_SOURCE_DIR_VSCP=/path/to/vscp` to CMake.

If you previously configured a Mongoose-based build, use a fresh build
directory. CMake does not remove previously downloaded sources or build
artifacts.

## How to build on Windows

### Install Visual Studio 2022 Build Tools

Download Visual Studio 2022 Build Tools from
<https://visualstudio.microsoft.com/downloads/>. In the Visual Studio
Installer, select the **Desktop development with C++** workload.

### Install CMake and Git

Install the latest version of [CMake](https://cmake.org/download/) and
[Git for Windows](https://gitforwindows.org/).

### Install vcpkg

Open a Visual Studio 2022 x64 Native Tools Command Prompt and run:

```bat
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
bootstrap-vcpkg.bat
vcpkg integrate install
vcpkg install dlfcn-win32:x64-windows
vcpkg install expat:x64-windows
vcpkg install openssl:x64-windows
vcpkg install pthreads:x64-windows
```

### Clone the repository

```bash
git clone https://github.com/grodansparadis/vscp-helper-lib.git
```

Third-party code (the VSCP main project, spdlog, and nlohmann/json) is
downloaded automatically by CMake when you configure the project.

### Build the library

```bash
cd vscp-helper-lib
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
-DVCPKG_TARGET_TRIPLET=x64-windows ^
-DVCPKG_ROOT=G:/vcpkg ^
-DCMAKE_TOOLCHAIN_FILE=G:/vcpkg/scripts/buildsystems/vcpkg.cmake
```

Adjust the vcpkg paths if you installed it somewhere other than `G:/vcpkg`.

Build the library in Release mode with:

```bash
cmake --build build --config Release
```

You can also build with MSBuild:

```bash
msbuild build\libvscphelper.sln /p:Configuration=Release
```

Alternatively, open `build\libvscphelper.sln` in Visual Studio 2022.

To create an installation package for Windows, run this from the build
directory:

```bash
cd build
cpack
```

## Manual as PDF

The whole manual is available as a PDF:
[vscp-helper-lib.pdf](https://github.com/grodansparadis/vscp-helper-lib/releases/download/docs-latest/vscp-helper-lib.pdf) (latest, made from the docs on master).
Every release includes the PDF manual of its own version, made by the
**PDF manual** workflow; see [docs/tools/README.md](docs/tools/README.md).
