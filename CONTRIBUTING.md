# Contributing to OpenMirrorPhone

Thank you for wanting to help! OpenMirrorPhone is a free, open-source project, and every
bug report, idea, fix and improvement makes it better for everyone.

## Ways to help

- **Report a bug.** Open an [issue](https://github.com/ImElio/openmirrorphone/issues) with
  your Windows version, the device and iOS/iPadOS/macOS version you mirror from, what you did
  and what happened. A log helps a lot: build the console version (see
  [Building](#building)) and run it with `-d`.
- **Suggest a feature.** Open an issue describing what you'd like to do and why.
- **Improve the documentation.** Typos, unclear steps and missing troubleshooting tips are
  all welcome.
- **Send code.** See below.

Security problems are the exception: please don't open a public issue, follow
[SECURITY.md](SECURITY.md) instead.

## Pull requests

1. Fork the repository and create a branch for your change.
2. Keep the change focused: one fix or feature per pull request.
3. Build it with no warnings (`-Wall -Wextra` are on) and test the affected flow with an
   emulator or real device, following the [checklist](#testing-checklist).
4. In the pull request, say what changed, why, and how you tested it (device, iOS version).

### Code style

- C++17, 4-space indentation, lines up to about 120 characters.
- Match the code around your change: naming, comments, error handling.
- Comments explain *why*, not *what*.
- Text shown to users is in English.
- Don't edit `third_party/airplay/` except when updating it from UxPlay (see
  [Updating the AirPlay core](#updating-the-airplay-core)). Fixes that belong in the AirPlay
  core are best sent to [UxPlay](https://github.com/FDH2/UxPlay) as well.
- Don't use Apple trademarks (the AirPlay icon, the Apple logo) in the UI or the logo.

### Testing checklist

There are no automated app tests yet: changes are checked by hand with an Apple device or an
Android emulator/device.

- [ ] The PC appears in Screen Mirroring and mirroring starts
- [ ] Sound plays, and the volume buttons on the device change it
- [ ] Settings: changing the audio output moves the mirrored sound to that Windows device
- [ ] Full screen with double-click and F11; Esc leaves it
- [ ] R starts and stops a recording; the MP4 opens in VLC with picture and sound in sync
- [ ] S saves a valid PNG to `Pictures\OpenMirrorPhone`
- [ ] Settings: renaming the receiver shows the new name after reopening Screen Mirroring
- [ ] Settings: a session can be renamed (its MP4 too) and deleted
- [ ] Stopping mirroring on the device returns to the waiting screen
- [ ] If you touched the updater: an update from a local feed installs and shows What's New
      (see [Publishing a release](#what-the-auto-updater-expects))
- [ ] Android: the receiver stays off by default, starts from **Settings > Android**, and stops
      listening when disabled or when Windows exits
- [ ] Android: the companion connects with the copied `IP:port`, streams video and supported app playback audio without microphone capture, and can stop
      sharing from the app or notification
- [ ] Android: **Stream app audio** disables playback capture, and **Remember PC address** saves
      or clears the saved receiver address
- [ ] Android 14+: when sharing one app, leaving it shows a hidden-app notice on Windows and
      Android; returning to it clears the notice
- [ ] Android: **Settings > What's New** loads only `android-v*` release notes, offers a newer
      `-android.apk`, and retains the last fetched notes offline; the Home PayPal banner opens the
      project donation page

### Licence

OpenMirrorPhone is licensed under the [GPLv3](LICENSE). By contributing, you agree that your
contribution is released under the same licence.

Run `python tools/license_headers.py --fix` to add the project header to new
source files, or run it without arguments to check the headers. Enable the
repository's pre-commit hook once per clone with
`git config core.hooksPath .githooks`. When a staged file needs a header, the
hook adds it to the working copy. Stage the header and retry the commit.

## Building

### Environment

You need [MSYS2](https://www.msys2.org/) installed in `C:\msys64`. From the MSYS2 **UCRT64** shell:

```bash
pacman -Syu
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,openssl,libplist,ffmpeg,SDL2,SDL2_ttf,nsis}
```

`nsis` is only needed to build the installer with `package.sh`.

For debugging you also need `mingw-w64-ucrt-x86_64-gdb`; to regenerate the icons from the SVG
logo, `rsvg-convert` (part of `mingw-w64-ucrt-x86_64-librsvg`, already installed with FFmpeg).

### Development build

```bash
./build.sh
```

Builds `builds/build/openmirrorphone.exe` **with a console**, so the log is visible. The scripts run
from Git Bash or any bash and call the UCRT64 toolchain themselves.

To run it outside MSYS2, the DLLs must be on the PATH:

```bash
PATH="/c/msys64/ucrt64/bin:$PATH" ./build/openmirrorphone.exe -d
```

Debug build, to run under gdb:

```bash
MSYSTEM=UCRT64 /c/msys64/usr/bin/bash -lc "cmake -S . -B builds/build-dbg -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build builds/build-dbg"
PATH="/c/msys64/ucrt64/bin:$PATH" gdb -ex run --args builds/build-dbg/openmirrorphone.exe -d
```

### Android companion

The Android app is in `android/`. Open that folder in Android Studio with an Android SDK for API
36, or run `gradlew.bat assembleDebug` from it. The debug APK is written to
`android/app/build/outputs/apk/debug/app-debug.apk`. See [android/README.md](android/README.md) for
setup, current limitations and privacy details.

### Distributable package

```bash
./package.sh
```

It makes three things, all named after the version in `project(... VERSION x.y.z)`:

- `builds/dist/`: `OpenMirrorPhone.exe` **without a console** (`-DOPENMIRRORPHONE_GUI=ON`), every DLL
  it needs and `LICENSE.txt`. The DLLs are found by following the import tables of the exe
  and of each DLL, copying everything MSYS2 provides. It never relies on where Windows would
  load a DLL from on the build PC: a copy that happens to sit in `System32` there would be
  missing on every other PC. The script then checks that nothing is missing and stops if it is.
- `builds/release/OpenMirrorPhone-<version>-win64.zip`: `builds/dist/` zipped, files at the root. This is the
  portable version and what the auto-updater downloads.
- `builds/release/OpenMirrorPhone-<version>-setup.exe`: the installer, made with NSIS from
  `installer/OpenMirrorPhone.nsi`. It installs per user in `%LOCALAPPDATA%\Programs` (no
  administrator rights, and a folder the updater can write to), adds a Start menu shortcut,
  registers the uninstaller in Windows' installed apps and offers Apple's Bonjour download
  page if Bonjour is missing. Its side image comes from `installer/welcome.svg`.

See [Publishing a release](#publishing-a-release) for what to upload.

### Updating the AirPlay core

The core is a copy of UxPlay's `lib/` ([UxPlay](https://github.com/FDH2/UxPlay)); the commit
it comes from is in `third_party/airplay/VERSION`. To update it:

1. Clone UxPlay and copy its `lib/` over `third_party/airplay/`, leaving out `mdnsd/`.
2. Update `VERSION` with the new commit, and `LICENSE.UxPlay`.
3. Rebuild and check `src/airplay/receiver.cpp`: if `raop_callbacks_t` in `raop.h` has new
   callbacks, add them.

The `CMakeLists.txt` files inside `third_party/airplay` are not used: the libraries are
defined in the top-level `CMakeLists.txt`.

### Regenerating the icons from the logo

The brand kit already provides every size (see [Brand kit](#brand-kit)). If only
`assets/logo.svg` changes, regenerate the PNGs:

```bash
cd assets
for s in 16 24 32 48 64 128 256 512 1024; do rsvg-convert -w $s -h $s logo.svg -o icons/icon_$s.png; done
cp icons/icon_512.png logo.png
```

Then build `logo.ico` from the 16, 24, 32, 48, 64, 128 and 256 px versions (for example with
ImageMagick: `magick icons/icon_16.png icons/icon_24.png ... icons/icon_256.png logo.ico`) and
rebuild: `src/win32_resources/app.rc` embeds `logo.ico` in the exe.

## How the code is organised

| Path | Contents |
|---|---|
| `src/main.cpp` | SDL2 window, waiting screen, Settings gear button, full screen, keys, main loop |
| `src/airplay/receiver.cpp` | Starts Bonjour and the AirPlay server; receives the core's callbacks and forwards them |
| `src/playback/video_decoder.cpp` | H.264/H.265 decoding with FFmpeg; keeps only the newest frame |
| `src/playback/audio_player.cpp` | ALAC/AAC decoding, conversion to 16-bit PCM, SDL audio output selection and queue |
| `src/recording/screenshot.cpp` | Converts the newest decoded video frame to a PNG in the Pictures folder |
| `src/recording/recorder.cpp` | MP4 recording: H.264 remuxed as is, audio re-encoded to AAC-LC |
| `src/recording/sessions.cpp` | Session history in `%APPDATA%\OpenMirrorPhone\sessions.tsv`; renames recordings |
| `src/preferences/settings.cpp` | Receiver name saved in `%APPDATA%\OpenMirrorPhone\settings.ini` |
| `src/preferences/settings_dialog.cpp` | Native Settings dialog (name, session list, updates) and About box |
| `src/software_update/updater.cpp` | Reads GitHub Releases, downloads the zip, swaps the app's files, restarts |
| `src/software_update/update_dialog.cpp` | "Update available" (with download progress) and "What's New" dialogs |
| `src/windows_ui/welcome_dialog.cpp` | First-launch Welcome window with the PayPal donate button |
| `src/windows_ui/paypal_banner.cpp` | Loads and draws the PayPal button used by Welcome and Settings |
| `src/windows_ui/theme.cpp` | Light and dark theme: colours, dark title bars, dark controls |
| `src/network.cpp` | MAC address (receiver ID), PC name, data and video folders, UTF-8/UTF-16 helpers |
| `src/win32_resources/app.rc`, `src/win32_resources/resource.h` | Icon, manifest, dialog layouts, version info |
| `src/win32_resources/app.manifest.in` | Win32 manifest template for Common Controls and the application version |
| `third_party/airplay/` | UxPlay's AirPlay core (GPLv3); commit in `VERSION` |
| `third_party/bonjour/dns_sd.h` | Bonjour API header (Apple, BSD licence) |
| `assets/` | Brand kit: logo, icons, GitHub images |

### Design choices

**System Bonjour, not a built-in mDNS.** Apple's Bonjour service is almost always installed
on Windows already, and it holds port 5353. `dns_sd.c` loads `dnssd.dll` at run time, so the
app starts even without Bonjour and shows a clear error.

**Latency first.** The video decoder uses `AV_CODEC_FLAG_LOW_DELAY` and slice threading:
frame threading would add one frame of delay per thread. Only the newest decoded frame is
shown. Audio is played as soon as it arrives, and if the queue grows past 250 ms it is
flushed instead of letting the delay build up.

**No audio/video sync during playback.** With such a short buffer the difference is not
noticeable. Recording, on the other hand, uses the sender's NTP timestamps to align the
two tracks.

**Stable identity.** The receiver ID is the MAC address of the active network adapter, and
the receiver's Ed25519 public key (advertised as `pk`) comes from the key stored in
`%APPDATA%\OpenMirrorPhone\airplay.pem`. Both stay the same from one run to the next, so the
iPhone sees the same receiver every time.

**Editable name.** The name advertised over Bonjour is picked in this order: the `-n`
option, the name saved in `settings.ini`, the PC's name. When the user changes it in
Settings, `Receiver::rename` stops Bonjour and the AirPlay server and restarts them with the
same ID and key. Reopen Screen Mirroring on the iPhone to refresh its device list. The name is limited to 50 UTF-8 bytes, because the RAOP service is advertised
as `<12 hex digits>@<name>` and a DNS-SD label can't exceed 63 bytes.

**Classic native UI.** Settings and the other dialogs are plain Win32 resources (`app.rc`),
not drawn by SDL: they look and behave like any Windows program (Alt shortcuts, Tab, F2 to
rename in the list). Settings is a modal dialog: while it is open the mirrored image pauses,
and decoding and audio carry on in the background. Its Updates page fetches the release list
on its own thread and handles "Check for updates" and "Install update" itself, because the
main loop does not run while the dialog is open.

**Dark theme.** `theme.cpp` keeps the colours of both themes and applies them: the title bar
through `DwmSetWindowAttribute` (immersive dark mode), push buttons, lists and edit boxes
through Windows' own dark control themes (`DarkMode_Explorer`, `DarkMode_CFD`,
`DarkMode_ItemsView`), and everything else through the `WM_CTLCOLOR*` messages. Check boxes
use the classic look in dark mode, because the themed ones ignore the text colour; group
boxes are painted by a small subclass with a thin frame.

**Session history.** A session starts when a device begins mirroring (`VideoStarted`) and ends
when it stops, disconnects or the receiver is renamed. Recordings started during a session
are attached to it. The history is a tab-separated UTF-8 file, newest first. Renaming a
session renames its MP4 files to `<name>.mp4` (adding ` (2)` if needed); it is all or
nothing, so if one file is in use (still recording, or open in a player) nothing changes.
Deleted recordings go to the Recycle Bin.

**Self-update.** At startup a background thread fetches the GitHub release list (WinHTTP; the
JSON is parsed with libplist, already a dependency). If a release newer than the running
version has a `-win64.zip`, "Update available" is shown as soon as no device is mirroring,
with the notes of every version in between. Installing downloads the zip to `%TEMP%`, unpacks
it with Windows' own `tar.exe`, and moves each new file into the app folder. Files in use
(the running exe and DLLs) can't be overwritten but can be renamed, so each current file is
first renamed to `*.old`; if anything fails, everything is put back. The new version is then
started with `--after-update <pid>`: it waits for the old process to exit, so the two never
advertise the same receiver at once, and deletes the `*.old` files. The notes are passed to it
in `%APPDATA%\OpenMirrorPhone\whatsnew.txt` and shown once as "What's New"; `last_version` in
`settings.ini` remembers which version ran last, so an update installed by hand also gets its
What's New (fetched from GitHub). The `OPENMIRRORPHONE_UPDATE_FEED` environment variable
points the updater at another URL, for testing.

**Welcome window.** Shown once, the first time the app runs (`welcome_shown` in
`settings.ini`), before any update dialog and never while a device is mirroring. The PayPal
button is an owner-drawn push button: the PNG embedded in `app.rc` is decoded and scaled
with WIC and drawn with `AlphaBlend`, so its transparency is kept. It opens
`OPENMIRRORPHONE_DONATE_URL` (set in `CMakeLists.txt`) in the default browser.

**Static OpenSSL.** The core passes a `FILE*` to `PEM_read_PrivateKey`. With libcrypto in a
separate DLL, OpenSSL on Windows aborts with "no OPENSSL_Applink"; linking it statically
avoids the problem.

**No video-by-URL (HLS).** When you pick AirPlay in YouTube or similar apps, the iPhone sends
the video's address instead of the screen, and an HLS player is needed. That mode is not
advertised (bits 0 and 4 of the "features" set to zero): only Screen Mirroring is used.

### AirPlay core callbacks

`Receiver` registers a callback for every entry of `raop_callbacks_t`, unused ones included
(as empty functions), so it does not depend on which ones the core checks before calling.
Callbacks arrive on the core's threads: video and audio go straight to the decoder and the
recorder, connection events reach the window as SDL events (`Receiver::Event`).

| Callback | What it does |
|---|---|
| `video_process` | Passes the H.264 stream (Annex-B, already decrypted) to the decoder and recorder |
| `audio_process` | Passes audio packets (`ct`: 2 = ALAC, 4 = AAC-LC, 8 = AAC-ELD) |
| `video_set_codec` | Chooses H.264 or H.265 |
| `conn_init` / `conn_destroy` | Connection count, status on the waiting screen |
| `conn_reset` | Connection lost: the window restarts the HTTP/RTSP server |
| `audio_set_volume` | Volume from the iPhone, in dB from -30 to 0 (-144 = mute) |
| `report_client_request` | Always accepts (no PIN or password); remembers the device's name and model |

## Brand kit

The logo shows a phone casting its screen to a monitor: the waves between the two devices
stand for wireless mirroring.

<p align="center"><img src="assets/logo.png" width="128" alt="OpenMirrorPhone logo"></p>

| File | Use |
|---|---|
| `assets/logo.svg` | Vector logo, source of every other size |
| `assets/logo.png` | 512×512 PNG |
| `assets/logo.ico` | Icon of `OpenMirrorPhone.exe` (16 to 256 px, embedded by `src/win32_resources/app.rc`) |
| `assets/icons/icon_*.png` | PNGs from 16 to 1024 px |
| `assets/github/logo-wordmark.svg` | Logo and name, dark text: README header in light theme |
| `assets/github/logo-wordmark-dark.svg` | Same with light text: README header in dark theme |
| `assets/github/approved-concept-original.png` | Original approved concept, for reference |
| `assets/paypal-donate.png` | Donate button of the Welcome window (embedded by `src/win32_resources/app.rc`) |

| Colour | Hex | Where |
|---|---|---|
| Cyan → blue → deep blue | `#08B9ED` → `#087CFA` → `#0839DC` | Icon background, diagonal gradient |
| Screen blue | `#083C97` → `#061D58` | Phone and monitor screens |
| Night blue | `#131C32` | Wordmark text on light backgrounds |
| Accent blue | `#086CF4` / `#3FA9FF` | "Mirror" in the light / dark wordmark |

The wordmark uses **Segoe UI Bold**, with "Mirror" in the accent colour. Don't stretch,
rotate or recolour the logo; below 32 px use the icon, never the wordmark; don't place it
next to Apple marks or use "AirPlay" as part of the name.

To change the logo, replace the files keeping their names and paths, then run
`./package.sh`. If only `logo.svg` changes, regenerate the other sizes as described in
[Regenerating the icons from the logo](#regenerating-the-icons-from-the-logo).

## Publishing a release

This part is for maintainers.

### Steps

1. Update the Windows version in `CMakeLists.txt` (`project(... VERSION x.y.z)`).
   CMake sets the executable metadata and Win32 manifest version. The GitHub archive
   uses the three-part version and the Store package appends a fourth component of zero.
2. Run `./package.sh`. It builds the app and creates the setup and the zip in `builds/release/`.
3. Test the setup on a PC other than the build PC (or a clean Windows virtual machine):
   install, run the [testing checklist](#testing-checklist), uninstall.
4. Tag and publish the release with **both** files attached, the setup for people and the zip
   for the auto-updater:

   ```bash
   git tag v0.1.0 && git push --tags
   gh release create v0.1.0 builds/release/OpenMirrorPhone-0.1.0-setup.exe builds/release/OpenMirrorPhone-0.1.0-win64.zip \
     --title "OpenMirrorPhone 0.1.0" --notes-file builds/release/notes-0.1.0.md
   ```

### Microsoft Store MSIX

The Store release has its own build and publication process. On the Windows build PC,
install the Windows SDK with MakeAppx in addition to the existing MSYS2 dependencies.
Use the package identity values from Partner Center:

```powershell
.\installer\package-msix.ps1 -IdentityName '<Package/Identity/Name>' `
    -Publisher '<Package/Identity/Publisher>' -PublisherDisplayName '<Publisher display name>' `
    -PackageVersion '0.1.3.0'
```

The script builds `OPENMIRRORPHONE_DISTRIBUTION=store`, collects the native DLLs in
`builds/store-dist/` and creates an unsigned x64 MSIX in `builds/release/`. The
Store submission uses the real Partner Center identity. Its certification and
publication are independent of GitHub tags and automatic updates.

Use a zero fourth component and increase the package version for each update
under the same Store identity. For app version `0.1.3`, the package version is
`0.1.3.0`. The app version determines the version shown in Settings and the
default release notes file.

Write Store release notes in UTF-8 under `installer/store-notes/<app-version>.txt`,
or pass `-ReleaseNotesPath` for notes specific to a package. The packager puts those
notes inside the MSIX, where the What’s New page reads them offline.

For local testing, build with identity `OpenMirrorPhone.Dev`, publisher
`CN=OpenMirrorPhone Development` and publisher display name
`OpenMirrorPhone Development`. Run `installer/sign-dev-msix.ps1 -PackagePath <msix>`
to produce a signed copy and public certificate in `builds/msix-dev/`. On a test
PC, verify the certificate's thumbprint and import the public certificate into
`Cert:\LocalMachine\TrustedPeople` from an elevated PowerShell. Verify the signed
copy with `signtool verify /pa <signed-msix>`, then install it with
`Add-AppxPackage -Path <signed-msix>` as the test user.

The manifest runs the same Win32 app as a full-trust desktop process. The package
includes the FFmpeg and SDL2 dependencies. AirPlay still uses Apple's separately
installed Bonjour service and opens Apple's support page if it is unavailable.
The desktop process hosts the AirPlay receiver and, when enabled, the Android
receiver on TCP port 24862. The package declares no firewall rules.

Before submitting, install the package on a clean Windows PC and run the
[testing checklist](#testing-checklist). In particular, check the following:

- Confirm Settings → Updates shows the running version and opens the Store updates page.
  Confirm there is no GitHub update action. Run the same check in a standalone
  GitHub install and verify it can check for and install updates from GitHub Releases.
- Confirm Bonjour discovery and incoming AirPlay and Android connections from
  another device on a private network. Repeat with Bonjour absent and verify the
  prompt. Check the Windows Firewall prompt and traffic after a package update.
- Verify settings, pairing and session history persist across a package update.
  Windows can virtualize AppData for packaged apps. Verify that MP4 recordings and
  screenshots are accessible in the user's Videos and Pictures folders.
- Check the executable and package versions match, run Windows App Certification Kit
  and complete Partner Center validation for the full-trust capability.

### Android companion releases

Android has an independent version sequence and release channel. Set `versionName` in
`android/app/build.gradle.kts` to the Android version and increase `versionCode` for every APK.
Build and test the signed release APK, then attach it to an Android-specific GitHub release:

```bash
git tag android-v0.1.0
gh release create android-v0.1.0 builds/release/OpenMirrorPhone-0.1.0-android.apk \
  --title "OpenMirrorPhone Android 0.1.0" --notes-file builds/release/notes-android-v0.1.0.md
```

Keep Windows release tags in the `vX.Y.Z` form and Android tags in the `android-vX.Y.Z` form.
The Windows updater ignores `android-*`; Android **What's New** scans only stable `android-v*`
releases and offers a newer APK asset named `OpenMirrorPhone-X.Y.Z-android.apk`. The same Android
signing key must be used for every APK so users can install updates over the existing app.

The first time, create the repository with
`gh repo create openmirrorphone --public --source . --push`. In the repository settings,
enable **Private vulnerability reporting** (Settings → Code security), which
[SECURITY.md](SECURITY.md) relies on.

### What the auto-updater expects

Installed copies check `https://api.github.com/repos/ImElio/openmirrorphone/releases` at
startup (the repository is set by `OPENMIRRORPHONE_GITHUB_REPO` in `CMakeLists.txt`). A
release is offered as an update when:

- its tag is `vX.Y.Z` (or `X.Y.Z`) and higher than the installed version;
- it is a normal release: drafts and pre-releases are ignored, so a pre-release is a safe way
  to try a build before everyone gets it;
- it has an asset whose name ends in **`-win64.zip`**, with `OpenMirrorPhone.exe` at the root
  of the zip (as `package.sh` makes it);
- its description holds the notes shown in "Update available" and "What's New", so write them
  for users. Simple Markdown works: `## Headings`, `- bullets`, `**bold**`.

Never delete or re-tag a published release: installed copies decide what is newer by the
version number alone.

To test an update before publishing anything, serve a copy of the GitHub releases JSON and
the zip from a local web server, and start the old version with
`OPENMIRRORPHONE_UPDATE_FEED=http://127.0.0.1:8765/releases.json`.

### Licences of the bundled libraries

The zip contains the DLLs of FFmpeg, SDL2, libplist and their dependencies, taken from MSYS2.
MSYS2's FFmpeg includes x264 and x265, so it is under the GPL, which is compatible with
OpenMirrorPhone's GPLv3. The GPL requires the corresponding source to be available: list the
MSYS2 package versions in the release notes (`pacman -Q` in the UCRT64 shell) and link to
https://github.com/msys2/MINGW-packages.

### Good to know

- **SmartScreen.** The exe is not signed, so on first launch Windows shows "Windows protected
  your PC". Mention it in the release notes; removing it needs a paid code-signing certificate.
- **Antivirus.** Some products flag new unsigned executables. If that happens, submit the
  file to the vendor as a false positive.
