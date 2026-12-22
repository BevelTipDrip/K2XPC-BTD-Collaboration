#!/bin/sh
# get_toolchain.sh: downloads, verifies and trims K2XPC's toolchain into build/toolchain (build/downloads keeps the downloads).
#   LLVM 19.1.5 for Windows (github.com/llvm/llvm-project, Apache 2.0 with LLVM exception): checked against its GPG signature with the
#     LLVM release keys (releases.llvm.org/release-keys.asc); only clang-cl, lld-link and clang's headers are kept. Its full
#     licence text comes from the same tag of the source (the archive only holds a short notice), checked against its SHA-256.
#   Python 3.12.10 embeddable package for x64 (python.org, PSF licence): checked against python.org's MD5.
cd "$(dirname "$0")/../../build" || exit 1; set -e
T=clang+llvm-19.1.5-x86_64-pc-windows-msvc; U=https://github.com/llvm/llvm-project/releases/download/llvmorg-19.1.5
mkdir -p downloads; cd downloads
[ -f $T.tar.xz ] || curl -sSfL -o $T.tar.xz "$U/clang%2Bllvm-19.1.5-x86_64-pc-windows-msvc.tar.xz"
[ -f llvm.tar.xz.sig ] || curl -sSfL -o llvm.tar.xz.sig "$U/clang%2Bllvm-19.1.5-x86_64-pc-windows-msvc.tar.xz.sig"
[ -f release-keys.asc ] || curl -sSfL -o release-keys.asc https://releases.llvm.org/release-keys.asc
[ -f llvm-LICENSE.TXT ] || curl -sSfL -o llvm-LICENSE.TXT https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-19.1.5/llvm/LICENSE.TXT
[ -f python-3.12.10-embed-amd64.zip ] || curl -sSfL -o python-3.12.10-embed-amd64.zip https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip
export GNUPGHOME="$(pwd)/gnupg"; mkdir -p "$GNUPGHOME"; chmod 700 "$GNUPGHOME"; gpg --batch --quiet --import release-keys.asc
gpg --batch --verify llvm.tar.xz.sig $T.tar.xz 2>&1 | grep -q "Good signature" || { echo "LLVM: the signature does not match"; exit 1; }
[ "$(md5sum python-3.12.10-embed-amd64.zip | cut -d' ' -f1)" = fe8ef205f2e9c3ba44d0cf9954e1abd3 ] || { echo "Python: the checksum does not match"; exit 1; }
[ "$(sha256sum llvm-LICENSE.TXT | cut -d' ' -f1)" = 8d85c1057d742e597985c7d4e6320b015a9139385cff4cbae06ffc0ebe89afee ] || { echo "LLVM's licence: the checksum does not match"; exit 1; }
cd ..; rm -rf toolchain; mkdir -p toolchain/x toolchain/llvm/bin toolchain/llvm/lib toolchain/python
tar -xJf downloads/$T.tar.xz -C toolchain/x $T/bin/clang-cl.exe $T/bin/lld-link.exe $T/lib/clang/19/include
mv toolchain/x/$T/bin/clang-cl.exe toolchain/x/$T/bin/lld-link.exe toolchain/llvm/bin/; mv toolchain/x/$T/lib/clang toolchain/llvm/lib/
cp downloads/llvm-LICENSE.TXT toolchain/llvm/LICENSE.TXT; rm -rf toolchain/x
(cd toolchain/python && unzip -q ../../downloads/python-3.12.10-embed-amd64.zip)
echo "toolchain ready: $(toolchain/llvm/bin/clang-cl.exe --version | head -1), Python $(toolchain/python/python.exe -c 'import sys;print(sys.version.split()[0])')"
