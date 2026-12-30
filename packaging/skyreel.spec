# Build from the project folder with:
#   rpmbuild -bb --build-in-place --define "_topdir $PWD/build/rpm" packaging/skyreel.spec
%global debug_package %{nil}

Name:           skyreel
# Keep in step with CMakeLists.txt
Version:        0.1.0
Release:        1%{?dist}
Summary:        Stream videos from your OneDrive
License:        MIT
URL:            https://github.com/gapf2010/skyreel

BuildRequires:  gcc-c++
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel
BuildRequires:  mpv-devel
Requires:       hicolor-icon-theme
Recommends:     rclone
Recommends:     qt6-qtwayland

%description
Browse, search and play the videos in a personal OneDrive without
downloading them first.

%build
%cmake -G Ninja
%cmake_build

%install
%cmake_install

%files
%license %{_datadir}/licenses/skyreel/LICENSE
%doc README.md
%{_bindir}/skyreel
%{_datadir}/applications/skyreel.desktop
%{_datadir}/icons/hicolor/scalable/apps/skyreel.svg
