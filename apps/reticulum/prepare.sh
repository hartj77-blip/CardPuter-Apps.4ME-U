#!/usr/bin/env bash
# Reticulum and LXMF (both pure Python, not in Debian) as the wheels PyPI
# serves, into $WORK, checked against the sha256 pinned here. Kept if they
# are already there. payload() unpacks them for zeroos-rnsd.
#   RNS  1.6.2  https://pypi.org/project/rns/1.6.2/
#   LXMF 1.3.2  https://pypi.org/project/lxmf/1.3.2/
set -euo pipefail
fetch() {   # fetch <file> <sha256> <url>
    if [ -s "$WORK/$1" ] && echo "$2  $WORK/$1" | sha256sum -c --quiet - 2>/dev/null; then return 0; fi
    curl -fsSL --retry 3 -o "$WORK/$1.tmp" "$3"
    echo "$2  $WORK/$1.tmp" | sha256sum -c --quiet - || { echo "error: $1 is not the pinned file" >&2; exit 1; }
    mv -f "$WORK/$1.tmp" "$WORK/$1"
}
fetch rns-1.6.2-py3-none-any.whl 37257114f991c6d7717c94a4969dc549e46d1d1635f1c83e9d03065ddb200e16 \
    https://files.pythonhosted.org/packages/75/77/e10faf13d5ca573efc14c97e5c69622d5160b1395e03a97a3ccd6be8e4ed/rns-1.6.2-py3-none-any.whl
fetch lxmf-1.3.2-py3-none-any.whl 4246d790d9c06ef695e0d3d2d13238f0f2b8b5cec9b80f5e10db88047569e8f9 \
    https://files.pythonhosted.org/packages/aa/e4/f6bb633740de198409e70dad51acf46f86556f68940950350965dcee48d9/lxmf-1.3.2-py3-none-any.whl
