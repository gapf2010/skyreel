# Skyreel

Streams the videos in your personal OneDrive without downloading them first. Linux and Windows 10/11.
Built with Qt 6 and libmpv, so it plays what mpv and ffmpeg play. It only ever reads from OneDrive.

- Browse folders, search, and continue where you left off
- Subtitles (inside the video, or a `.srt`/`.ass`/`.ssa`/`.vtt` file with the same name next to it) and audio tracks
- Next and previous video in the folder, with automatic play of the next one
- Reconnects by itself when a OneDrive link expires or the connection drops

## Install on Linux

Needs Qt 6.4 or newer. First install the tools and libraries.

**Arch, Omarchy**

    sudo pacman -S --needed base-devel cmake ninja qt6-base mpv rclone

**Ubuntu 24.04 or newer** (the Qt in 22.04 is too old)

    sudo apt update
    sudo apt install g++ cmake ninja-build pkg-config qt6-base-dev libmpv-dev curl unzip

Ubuntu's own rclone can be years old, and OneDrive has changed since, so use the current one:

    curl -O https://downloads.rclone.org/rclone-current-linux-amd64.deb
    sudo apt install ./rclone-current-linux-amd64.deb

**Fedora**

    sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel mpv-devel rclone unzip

Fedora's own ffmpeg leaves out some video formats, notably H.265. For all of them, use the one from RPM Fusion:

    sudo dnf install https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
    sudo dnf swap ffmpeg-free ffmpeg --allowerasing

**Then, on any of them**, inside this folder:

    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr/local
    cmake --build build
    sudo cmake --install build

## Make packages

A package installs Skyreel like any other program, and lets you remove it or put it on another PC easily. Build each
one on the distribution it is for, ideally the same release. First install the tools and libraries listed for your
distribution above, then run the commands from this folder.

If you installed Skyreel with `cmake --install` before, remove that copy first. Otherwise it hides the packaged one:

    sudo xargs -d '\n' rm -f < build/install_manifest.txt

### Fedora (.rpm)

    sudo dnf install rpm-build
    rpmbuild -bb --build-in-place --define "_topdir $PWD/build/rpm" packaging/skyreel.spec
    sudo dnf install ./build/rpm/RPMS/*/skyreel-*.rpm

Remove it with `sudo dnf remove skyreel`.

### Ubuntu, Debian (.deb)

    sudo apt install dpkg-dev
    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build build
    (cd build && cpack -G DEB)
    sudo apt install ./build/skyreel_*.deb

Remove it with `sudo apt remove skyreel`.

### Arch, Omarchy (.pkg.tar.zst)

    cd packaging/arch
    makepkg -si

This builds and installs it. Use `makepkg -s` to only build it. Remove it with `sudo pacman -R skyreel`.

### New versions

Raise the version in `CMakeLists.txt`, `packaging/skyreel.spec` and `packaging/arch/PKGBUILD`, so that the package
manager sees an update. Delete the old packages before you build again.

## Install on Windows

Needs 64-bit Windows 10 or 11. Either way below gives you a folder with `skyreel.exe` and everything it needs.
Keep the folder together; you can move it anywhere or copy it to another PC.

### Build it on your PC

1. Install MSYS2 from <https://www.msys2.org>, or with `winget install MSYS2.MSYS2`.
2. Open **MSYS2 UCRT64** from the Start menu. The other MSYS2 terminals won't work. Update it:

       pacman -Syu

   If it closes the terminal, open it again and run the same command once more.
3. Install the tools and libraries:

       pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,qt6-base,mpv} unzip

4. Unpack and build. This assumes `skyreel.zip` is in your Downloads folder:

       cd ~
       unzip "$(cygpath -u "$USERPROFILE")/Downloads/skyreel.zip"
       cd skyreel
       cmake -B build -G Ninja
       cmake --build build
       ./package-windows.sh

5. Open the finished folder and start `skyreel.exe`:

       explorer "$(cygpath -w build/skyreel-windows)"

### Or let GitHub build it

Push this folder, including `.github`, to a GitHub repository. Open the repository's **Actions** tab, choose the
latest *build* run, and download **skyreel-windows** from *Artifacts* at the bottom. Unzip it and run `skyreel.exe`.

### Install rclone

In a normal Windows terminal (PowerShell):

    winget install Rclone.Rclone

Close and reopen the terminal so it finds rclone. Or download `rclone.exe` from <https://rclone.org/downloads/>
and put it next to `skyreel.exe`.

## Connect your OneDrive

### With rclone (easiest)

Run `rclone config`, choose *New remote*, name it `onedrive`, pick type `onedrive`, and accept the defaults.
Sign in when the browser opens. If it lists several drives, pick your personal OneDrive.
Then start Skyreel and press Connect.

### Directly, without rclone

Microsoft wants every app to have an ID, and no longer gives one to a personal account that has no "directory".
A free Azure account creates one, but asks for a card to check who you are. With that done:

1. Open <https://entra.microsoft.com>, go to *App registrations*, then *New registration*.
2. For supported account types, choose one that includes **personal Microsoft accounts**.
3. Add a redirect URI: platform **Mobile and desktop applications** (called *Public client/native* on the
   registration form), value `http://localhost`.
4. Copy the *Application (client) ID* into Skyreel's Connect window. No client secret is needed.

Skyreel asks only for `Files.Read`. Your password is typed on Microsoft's page and never reaches the app.

Direct sign-in uses OneDrive's own search, which is quick. With rclone, the first search reads the whole
folder tree, so it can take a while on a big drive.

## Keys

| Key | Action | Key | Action |
|---|---|---|---|
| Space | Play or pause | F, double-click | Fullscreen |
| Left, Right | 10 seconds | S, A | Subtitles, audio track |
| Page Down, Page Up | Back or forward 5 minutes | N, P | Next, previous video |
| Up, Down, wheel | Volume | M | Mute |
| H | Hardware decoding on or off | | |
| Esc | Leave fullscreen, then the video | Ctrl+F, F5, Backspace | Search, refresh, up |

## Where things are kept

Settings and watch history: `~/.config/skyreel` on Linux, `%LOCALAPPDATA%\skyreel` and `%APPDATA%\skyreel` on
Windows. A direct sign-in is kept there too: readable only by you on Linux, encrypted by Windows on Windows.

## Troubleshooting

- **Coloured pixels, a garbled picture or a video that won't play:** press H while it plays, or turn off *Hardware
  decoding* in the Account menu. Some graphics drivers have trouble with some formats. Skyreel remembers the choice, as
  `hardwareDecoding=false` in `skyreel.ini` (in the settings folder above; `%APPDATA%\skyreel` on Windows).
- `SKYREEL_MPV_OPTIONS="deband=yes" skyreel` passes options to mpv, separated by spaces.
- `SKYREEL_DEBUG=1 skyreel` prints mpv's log. It contains private links, so don't post it as it is.

## License

MIT, see [LICENSE](LICENSE). The libraries Skyreel uses, such as Qt, mpv and ffmpeg, have their own licenses (LGPL and
GPL). They matter if you share the Windows folder, because it contains copies of them.
