Summary: A digital camera image meta-data (Exif) parser.
Name: exiftags
Version: 1.02
Release: 1
License: BSD-4-Clause AND BSD-2-Clause
Group: Applications/Multimedia
Source: https://johnst.org/sw/exiftags/exiftags-%{version}.tar.gz
URL: https://johnst.org/sw/exiftags/
BuildRoot: %{_tmppath}/%{name}-%{version}-buildroot

%description
exiftags parses a JPEG or HEIC file looking for Exif (Exchangeable
Image File) data, formatting and printing image properties.
Digital cameras typically add Exif data to the image files
they produce containing information about the camera and
digitized image.  exiftags includes support for some camera
manufacturer-specific properties.

Included are two companion utilities: exifcom displays and
writes the UserComment Exif tag that some cameras include in
the image metadata they create. This program is useful for
recording caption or location information in the image file
itself. exiftime displays or adjusts date/time Exif tags and
can list image files ordered by their Exif date/time tags.

%prep
%setup -q

%build
make CFLAGS="$RPM_OPT_FLAGS"

%install
rm -rf $RPM_BUILD_ROOT
mkdir -p $RPM_BUILD_ROOT%{_bindir}
mkdir -p $RPM_BUILD_ROOT%{_mandir}/man1

install -s -m 755 exiftags $RPM_BUILD_ROOT%{_bindir}/exiftags
install -s -m 755 exifcom $RPM_BUILD_ROOT%{_bindir}/exifcom
install -s -m 755 exiftime $RPM_BUILD_ROOT%{_bindir}/exiftime
install -m 644 exiftags.1 $RPM_BUILD_ROOT%{_mandir}/man1/exiftags.1
install -m 644 exifcom.1 $RPM_BUILD_ROOT%{_mandir}/man1/exifcom.1
install -m 644 exiftime.1 $RPM_BUILD_ROOT%{_mandir}/man1/exiftime.1

%clean
rm -rf $RPM_BUILD_ROOT

%files
%defattr(-,root,root)
%license LICENSE
%doc README CHANGES

%{_bindir}/*
%{_mandir}/man?/*

%changelog
* Wed Dec 16 2026 Eric Johnston <emj@postal.net>
- Updated for version 1.02
* Sat Dec 15 2007 Eric Johnston <emj@postal.net>
- Updated for version 1.01
* Wed Jan 26 2005 Eric Johnston <emj@postal.net>
- Updated for version 1.00
* Tue May 11 2004 Eric Johnston <emj@postal.net>
- Updated for version 0.99.1.
* Wed Apr 21 2004 Eric Johnston <emj@postal.net>
- Updated for version 0.99.
* Fri Aug 15 2003 Eric Johnston <emj@postal.net>
- Updated for version 0.98.
* Thu Jan 30 2003 Eric Johnston <emj@postal.net>
- Updated for version 0.97.
* Sun Nov  4 2002 Eric Johnston <emj@postal.net>
- Updated for version 0.96.
* Thu Oct 31 2002 Eric Johnston <emj@postal.net>
- Updated for version 0.95.
* Sat Sep 28 2002 Eric Johnston <emj@postal.net>
- Created
