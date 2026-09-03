# Copyright (c) 2023, 2024, Alibaba and/or its affiliates. All Rights Reserved.
# 
# This program is free software; you can redistribute it and/or modify it under
# the terms of the GNU General Public License, version 2.0, as published by the
# Free Software Foundation.
# 
# This program is also distributed with certain software (including but not
# limited to OpenSSL) that is licensed under separate terms, as designated in a
# particular file or component or in included license documentation. The authors
# of MySQL hereby grant you an additional permission to link the program and
# your derivative works with the separately licensed software that they have
# included with MySQL.
# 
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
# FOR A PARTICULAR PURPOSE. See the GNU General Public License, version 2.0,
# for more details.
# 
# You should have received a copy of the GNU General Public License along with
# this program; if not, write to the Free Software Foundation, Inc.,
# 51 Franklin St, Fifth Floor, Boston, MA 02110-1301  USA
#

#####################################
Name:          t-polardbx-engine-xtrabackup
Version:       8.0.42
Release:       %(echo $RELEASE)%{?dist}
Summary:       XtraBackup online backup for MySQL / InnoDB

Group:         Applications/Databases
License:       GPLv2
URL:           http://gitlab.alibaba-inc.com/GalaxyEngine/percona-xtrabackup


%if "%{?dist}" == ".alios7"
BuildRequires: devtoolset-7-gcc, devtoolset-7-gcc-c++, devtoolset-7-binutils
BuildRequires: python-sphinx
%endif

%if "%{?dist}" == ".alios8"  || "%{?dist}" == ".al8"
BuildRequires: gcc, gcc-c++, binutils
BuildRequires: python3-sphinx
%endif

%if "%{?dist}" == ".alios7" || "%{?dist}" == ".alios8"  || "%{?dist}" == ".al8"
BuildRequires: cmake >= 3.8.2, automake >= 1.13, gettext >= 0.19.3
BuildRequires: make, libaio-devel, ncurses-devel, readline-devel
BuildRequires: zlib-devel, libev-devel, libcurl-devel, libstdc++-static, openssl-devel
BuildRequires: bison, libudev-devel, rsync, gettext-devel, transfig, texinfo
%endif

BuildRoot:     %{_tmppath}/%{name}-%{version}-%{release}-root
Packager:      jianwei.zhao@alibaba-inc.com
AutoReqProv:   no
Prefix:        /u01/polardbx_engine_xtrabackup80

%define _mandir /usr/share/man
# do not strip binary files, just compress man doc
%define __os_install_post /usr/lib/rpm/brp-compress
%define _unpackaged_files_terminate_build 0
%define link_dir /opt/polardbx_backup
%global __python %{__python3}

%description
Percona XtraBackup is OpenSource online (non-blockable) backup solution for InnoDB and XtraDB engines


%prep
echo "dist" %{?dist}
echo "_arch" %{?_arch}
echo "_target_cpu" %{?_target_cpu}
echo "_target_os" %{?_target_os}
echo "_target_vendor" %{?_target_vendor}

echo "_host_cpu" %{?_host_cpu}
echo "_host_os" %{?_host_os}
echo "__host_vendor" %{?__host_vendor}

echo "_build_cpu" %{?_build_cpu}
echo "_build_os" %{?_build_os}
echo "_build_vendor" %{?_build_vendor}
if [-f /etc/redhat-release]; then
    cat /etc/redhat-release
fi

%build
cd $OLDPWD/../

%if "%{?dist}" == ".alios8" || "%{?dist}" == ".al8"
    CC=gcc
    CXX=g++
%else
    CC=/opt/rh/devtoolset-7/root/usr/bin/gcc
    CXX=/opt/rh/devtoolset-7/root/usr/bin/g++
%endif

%if "%{?dist}" == ".alios7"
    CMAKE_BIN=cmake
%else
    CMAKE_BIN=cmake3
%endif

%if "%{?_arch}" == "aarch64"
    CFLAGS="-O3 -g -fexceptions -fno-strict-aliasing -Wl,-Bsymbolic"
    CXXFLAGS="-O3 -g -fexceptions -fno-strict-aliasing -Wl,-Bsymbolic"
%else
    CFLAGS="-O3 -g -fexceptions  -static-libgcc -static-libstdc++ -fno-omit-frame-pointer -fno-strict-aliasing"
    CXXFLAGS="-O3 -g -fexceptions -static-libgcc -static-libstdc++ -fno-omit-frame-pointer -fno-strict-aliasing"
%endif

export CC CXX CFLAGS CXXFLAGS CMAKE_BIN

cat extra/boost/boost_1_77_0.tar.bz2.*  > extra/boost/boost_1_77_0.tar.bz2

$CMAKE_BIN -DBUILD_CONFIG=xtrabackup_release \
      -DCMAKE_BUILD_TYPE="RelWithDebInfo" \
      -DCMAKE_INSTALL_PREFIX=%{prefix} \
      -DINSTALL_MANDIR=%{_mandir} \
      -DWITH_BOOST="./extra/boost/boost_1_77_0.tar.bz2" \
      -DINSTALL_PLUGINDIR="lib/plugin" \
      -DWITH_SSL=openssl               \
      -DWITH_COMPONENT_KEYRING_KMIP=0        \
      -DFORCE_INSOURCE_BUILD=1 .

MIN_PARALLEL=$(($(cat /proc/cpuinfo | grep processor | wc -l) < 80 ? $(cat /proc/cpuinfo | grep processor | wc -l) : 80))
make -j $MIN_PARALLEL || make  -j $MIN_PARALLEL

%install
cd $OLDPWD/../
rm -rf $RPM_BUILD_ROOT
make DESTDIR=${RPM_BUILD_ROOT} install

find $RPM_BUILD_ROOT -name "libprotobuf*"
rm -rf $RPM_BUILD_ROOT/%{_libdir}/libmysqlservices.a
rm -rf $RPM_BUILD_ROOT/usr/lib/libmysqlservices.a
rm -rf $RPM_BUILD_ROOT/usr/docs/INFO_SRC
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man8
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/c*
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/m*
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/i*
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/l*
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/p*
rm -rf $RPM_BUILD_ROOT/%{_mandir}/man1/z*
rm -rf $RPM_BUILD_ROOT/%{prefix}/xtrabackup-test

%clean
rm -rf $RPM_BUILD_ROOT

%files
%defattr(-,root,root,-)
%{prefix}/bin/xtrabackup
%{prefix}/bin/xbstream
%{prefix}/bin/xbcrypt
%{prefix}/bin/xbcloud
%{prefix}/bin/xbcloud_osenv
%{prefix}/lib/plugin/keyring_file.so
%{prefix}/lib/plugin/keyring_rds.so
%{prefix}/bin/mysqlbinlogtailor
%if "%{?_arch}" == "aarch64"
%{prefix}/lib/private/libprotobuf*
%endif


%post
rm -rf %{link_dir}
ln -nsf %{prefix} %{link_dir}

%changelog
* Fri Aug 31 2018 Evgeniy Patlan <evgeniy.patlan@percona.com>
- Packaging for 8.0