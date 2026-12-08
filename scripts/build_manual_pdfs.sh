#!/usr/bin/env bash
# Builds the EN and IT PDF manuals with the release toolchain: pandoc 3.14 and typst 0.13.1,
# both pinned by version and sha256. The release workflow and the CI pull-request check both
# run this script, so a pull request is checked with the same tools that build the release
# assets. pandoc comes from its own release rather than the ubuntu-24.04 archive (3.1.3), whose
# Typst writer sizes table columns to their content instead of the page width.
#
# Usage: scripts/build_manual_pdfs.sh <out-dir> <tag>   (on an ubuntu-24.04 x86_64 runner)
set -euo pipefail

OUT_DIR="${1:?usage: build_manual_pdfs.sh <out-dir> <tag>}"
TAG="${2:?usage: build_manual_pdfs.sh <out-dir> <tag>}"
TAG="${TAG//\//-}"

PANDOC_VER="3.14"
# Digest published by GitHub for the release asset.
PANDOC_SHA256="c5f4720cdefb3f7bdc5d07202ef579feef0d1370773c873804dd8fdaa8c4f1b8"
TYPST_VER="0.13.1"
# Pinned on first download (2026-12-08): GitHub publishes no digest for this asset.
TYPST_SHA256="7d214bfeffc2e585dc422d1a09d2b144969421281e8c7f5d784b65fc69b5673f"

# Liberation Sans is the body font the template falls back to off macOS; on ubuntu-24.04
# fonts-dejavu-core alone gives typst only DejaVu Sans Mono, so the font is installed here
# rather than taken from whatever the runner image happens to ship.
sudo apt-get update
sudo apt-get install -y --no-install-recommends curl xz-utils fonts-dejavu-core fonts-liberation

TOOLS="$(mktemp -d)"
curl -fsSL -o "${TOOLS}/pandoc.tar.gz" \
  "https://github.com/jgm/pandoc/releases/download/${PANDOC_VER}/pandoc-${PANDOC_VER}-linux-amd64.tar.gz"
echo "${PANDOC_SHA256}  ${TOOLS}/pandoc.tar.gz" | sha256sum -c -
tar -xzf "${TOOLS}/pandoc.tar.gz" --strip-components=2 -C "${TOOLS}" "pandoc-${PANDOC_VER}/bin/pandoc"

curl -fsSL -o "${TOOLS}/typst.tar.xz" \
  "https://github.com/typst/typst/releases/download/v${TYPST_VER}/typst-x86_64-unknown-linux-musl.tar.xz"
echo "${TYPST_SHA256}  ${TOOLS}/typst.tar.xz" | sha256sum -c -
tar -xJf "${TOOLS}/typst.tar.xz" --strip-components=1 -C "${TOOLS}"

export PATH="${TOOLS}:${PATH}"
# The static typst build finds system fonts only through a fontconfig setup; point it at
# the font directory so the build does not depend on how the image configures fontconfig.
export TYPST_FONT_PATHS=/usr/share/fonts

# The generator calls whatever pandoc and typst come first on PATH: make sure they are these.
[ "$(pandoc --version | head -n 1)" = "pandoc ${PANDOC_VER}" ] || { echo "wrong pandoc: $(command -v pandoc)" >&2; exit 1; }
case "$(typst --version)" in "typst ${TYPST_VER} "*) ;; *) echo "wrong typst: $(command -v typst)" >&2; exit 1 ;; esac
pandoc --version | head -n 1
typst --version

python3 scripts/generate_manuals.py --pdf --out-dir "${OUT_DIR}" --tag "${TAG}"

# The generator stops on a pandoc or typst error; this also catches a missing or empty file.
for lang in EN IT; do
  pdf="${OUT_DIR}/OldSchoolBox-${TAG}-Manual-${lang}.pdf"
  if [ ! -s "${pdf}" ] || [ "$(head -c 5 "${pdf}")" != "%PDF-" ]; then
    echo "missing or invalid PDF: ${pdf}" >&2
    exit 1
  fi
  # typst falls back to its own serif when no listed font is installed: the body font must
  # be one the template names.
  if ! grep -aqE '/BaseFont */[A-Z]{6}\+(LiberationSans|HelveticaNeue|Inter)' "${pdf}"; then
    echo "body font not embedded in ${pdf}: typst fell back to its default font" >&2
    exit 1
  fi
  echo "built ${pdf} ($(wc -c < "${pdf}") bytes)"
done
