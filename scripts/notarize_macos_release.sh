#!/usr/bin/env bash
# Signs the macOS assets of a draft GitHub release with a Developer ID, notarizes and staples
# them, and puts them back in the draft. Runs on a Mac that holds the Developer ID Application
# certificate in its keychain and a notarytool keychain profile (xcrun notarytool
# store-credentials): no signing secret ever goes to CI.
#
# The release workflow builds the macOS assets (universal zip and DMG, ad-hoc signed) and
# creates the release as a draft. This script then:
#   1. downloads OldSchoolBox-<tag>-macOS-universal.zip and .dmg from the draft;
#   2. signs the app, the VST3 and the AU with the hardened runtime and a secure timestamp;
#   3. notarizes the three bundles and staples the ticket to each;
#   4. rebuilds the zip (same layout) and the DMG (app, Plugins/, Applications link) from the
#      stapled bundles, signs, notarizes and staples the DMG;
#   5. checks the result with codesign, stapler and spctl;
#   6. uploads both files to the draft, replacing the ad-hoc ones, and updates SHA256SUMS.txt.
# Publishing the draft stays a separate, manual step (gh release edit <tag> --draft=false).
#
# Usage:
#   OSB_SIGN_IDENTITY="Developer ID Application: <name> (<team>)" \
#   OSB_NOTARY_PROFILE=<keychain profile> \
#   scripts/notarize_macos_release.sh <tag> [--from-dir DIR] [--no-upload]
#     --from-dir DIR  take the zip and the DMG from DIR instead of the draft (test runs)
#     --no-upload     leave the signed files in the work folder and change nothing on GitHub
# Run it from the repository, or set GH_REPO=owner/name to name the GitHub repository.
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }

TAG="${1:-}"
[ -n "${TAG}" ] || die "usage: $0 <tag> [--from-dir DIR] [--no-upload]"
shift
FROM_DIR=""
UPLOAD=1
while [ $# -gt 0 ]; do
  case "$1" in
    --from-dir) FROM_DIR="${2:-}"; [ -n "${FROM_DIR}" ] || die "--from-dir needs a folder"; shift 2 ;;
    --no-upload) UPLOAD=0; shift ;;
    *) die "unknown option $1" ;;
  esac
done

[ "$(uname -s)" = "Darwin" ] || die "needs macOS (codesign, notarytool, stapler)"
: "${OSB_SIGN_IDENTITY:?set OSB_SIGN_IDENTITY to the Developer ID Application identity}"
: "${OSB_NOTARY_PROFILE:?set OSB_NOTARY_PROFILE to a notarytool keychain profile}"
security find-identity -v -p codesigning | grep -qF "\"${OSB_SIGN_IDENTITY}\"" \
  || die "identity not found in the keychain: ${OSB_SIGN_IDENTITY}"
case "${OSB_SIGN_IDENTITY}" in "Developer ID Application:"*) ;; *) die "OSB_SIGN_IDENTITY must be a Developer ID Application identity" ;; esac

BASE="OldSchoolBox-${TAG}-macOS-universal"
ZIP="${BASE}.zip"
DMG="${BASE}.dmg"

# Everything below runs in the work folder, outside the repository: resolve what depends on
# the current folder first. gh finds the repository from the git remote of the current folder,
# so pin it in GH_REPO; a relative --from-dir is made absolute.
if [ -n "${FROM_DIR}" ]; then
  FROM_DIR="$(cd "${FROM_DIR}" && pwd)" || die "--from-dir folder not found"
fi
if [ -z "${FROM_DIR}" ] || [ "${UPLOAD}" = 1 ]; then
  command -v gh >/dev/null || die "gh not found"
  if [ -z "${GH_REPO:-}" ]; then
    GH_REPO="$(gh repo view --json nameWithOwner --jq .nameWithOwner)" \
      || die "cannot tell the GitHub repository: run from the repository or set GH_REPO=owner/name"
  fi
  export GH_REPO
  echo "repository: ${GH_REPO}"
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/osb-notarize.XXXXXX")"
echo "work folder: ${WORK}"
cd "${WORK}"

# 1. Inputs
if [ -n "${FROM_DIR}" ]; then
  cp "${FROM_DIR}/${ZIP}" "${FROM_DIR}/${DMG}" .
else
  is_draft="$(gh release view "${TAG}" --json isDraft --jq .isDraft)" \
    || die "cannot read release ${TAG} of ${GH_REPO}"
  [ "${is_draft}" = "true" ] || die "release ${TAG} is not a draft: notarize before publishing"
  gh release download "${TAG}" --pattern "${ZIP}" --pattern "${DMG}" --pattern SHA256SUMS.txt
fi
[ -f "${ZIP}" ] && [ -f "${DMG}" ] || die "missing ${ZIP} or ${DMG}"
mkdir in && ditto -x -k "${ZIP}" in
SRC="in/${BASE}"
APP="${SRC}/OldSchoolBox.app"
VST3="${SRC}/OldSchoolBox.vst3"
AU="${SRC}/OldSchoolBox.component"
for b in "${APP}" "${VST3}" "${AU}"; do
  [ -d "${b}" ] || die "missing ${b} in ${ZIP}"
  bin="${b}/Contents/MacOS/OldSchoolBox"
  archs="$(lipo -archs "${bin}")"
  case " ${archs} " in *" arm64 "*) ;; *) die "${bin} has no arm64 slice (${archs})" ;; esac
  case " ${archs} " in *" x86_64 "*) ;; *) die "${bin} has no x86_64 slice (${archs})" ;; esac
done

notarize() {  # notarize <file>: submit, wait, fail with the log unless Accepted
  local out id status
  out="$(xcrun notarytool submit "$1" --keychain-profile "${OSB_NOTARY_PROFILE}" --wait --output-format json)"
  id="$(printf '%s' "${out}" | python3 -c 'import sys, json; print(json.load(sys.stdin).get("id", ""))')"
  status="$(printf '%s' "${out}" | python3 -c 'import sys, json; print(json.load(sys.stdin).get("status", ""))')"
  echo "notarization of $(basename "$1"): ${status} (id ${id})"
  if [ "${status}" != "Accepted" ]; then
    [ -n "${id}" ] && xcrun notarytool log "${id}" --keychain-profile "${OSB_NOTARY_PROFILE}" >&2 || true
    die "notarization of $1 was ${status:-not returned}"
  fi
}

# 2-3. Sign the bundles, notarize them together, staple each
for b in "${APP}" "${VST3}" "${AU}"; do
  codesign --force --options runtime --timestamp --sign "${OSB_SIGN_IDENTITY}" "${b}"
  codesign --verify --deep --strict --verbose=2 "${b}"
done
mkdir bundles && cp -R "${APP}" "${VST3}" "${AU}" bundles/
ditto -c -k --keepParent bundles bundles.zip
notarize bundles.zip
for b in "${APP}" "${VST3}" "${AU}"; do
  xcrun stapler staple "${b}"
  xcrun stapler validate "${b}"
done
spctl -a -vvv -t exec "${APP}" 2>&1 | tee spctl-app.txt
grep -q "source=Notarized Developer ID" spctl-app.txt || die "Gatekeeper does not accept the app as notarized"

# 4. Rebuild the zip and the DMG from the stapled bundles
mkdir out
(cd in && ditto -c -k --sequesterRsrc --keepParent "${BASE}" "../out/${ZIP}")
STAGE="dmg_stage"
mkdir -p "${STAGE}/Plugins"
cp -R "${APP}" "${STAGE}/"
cp -R "${VST3}" "${AU}" "${STAGE}/Plugins/"
ln -s /Applications "${STAGE}/Applications"
for attempt in 1 2 3 4 5; do  # same create + verify retry as release.yml
  if hdiutil create -volname "OldSchoolBox ${TAG}" -srcfolder "${STAGE}" -ov -format UDZO "out/${DMG}" \
     && hdiutil verify "out/${DMG}"; then
    break
  fi
  [ "${attempt}" -lt 5 ] || die "hdiutil create or verify failed ${attempt} times"
  rm -f "out/${DMG}"
  sleep $((attempt * 10))
done
codesign --force --timestamp --sign "${OSB_SIGN_IDENTITY}" "out/${DMG}"
notarize "out/${DMG}"
xcrun stapler staple "out/${DMG}"
xcrun stapler validate "out/${DMG}"

# 5. Check what a user downloads: the DMG and the app inside it, the zip contents
spctl -a -vvv -t open --context context:primary-signature "out/${DMG}" 2>&1 | tee spctl-dmg.txt
grep -q "source=Notarized Developer ID" spctl-dmg.txt || die "Gatekeeper does not accept the DMG as notarized"
MNT="$(mktemp -d "${WORK}/mnt.XXXXXX")"
hdiutil attach -nobrowse -readonly -mountpoint "${MNT}" "out/${DMG}" >/dev/null
check_ok=1
xcrun stapler validate "${MNT}/OldSchoolBox.app" || check_ok=0
xcrun stapler validate "${MNT}/Plugins/OldSchoolBox.vst3" || check_ok=0
xcrun stapler validate "${MNT}/Plugins/OldSchoolBox.component" || check_ok=0
spctl -a -t exec "${MNT}/OldSchoolBox.app" || check_ok=0
hdiutil detach "${MNT}" >/dev/null
[ "${check_ok}" = 1 ] || die "the bundles inside the DMG are not notarized and stapled"
mkdir zipcheck && ditto -x -k "out/${ZIP}" zipcheck
for b in OldSchoolBox.app OldSchoolBox.vst3 OldSchoolBox.component; do
  xcrun stapler validate "zipcheck/${BASE}/${b}"
done
(cd out && shasum -a 256 "${ZIP}" "${DMG}")

# 6. Back to the draft
if [ "${UPLOAD}" = 0 ]; then
  echo "signed and notarized files in ${WORK}/out (nothing uploaded)"
  exit 0
fi
[ -f SHA256SUMS.txt ] || die "SHA256SUMS.txt missing from the draft"
for f in "${ZIP}" "${DMG}"; do
  grep -q "  ${f}\$" SHA256SUMS.txt || die "${f} is not listed in SHA256SUMS.txt"
done
python3 - "${ZIP}" "${DMG}" <<'PY'
import hashlib, sys
names = sys.argv[1:]
lines = open("SHA256SUMS.txt").read().splitlines()
out = []
for line in lines:
    digest, name = line.split("  ", 1)
    if name in names:
        digest = hashlib.sha256(open(f"out/{name}", "rb").read()).hexdigest()
    out.append(f"{digest}  {name}")
open("SHA256SUMS.txt", "w").write("\n".join(out) + "\n")
PY
gh release upload "${TAG}" "out/${ZIP}" "out/${DMG}" SHA256SUMS.txt --clobber
mkdir verify && (cd verify && gh release download "${TAG}" && shasum -a 256 -c SHA256SUMS.txt)
echo "draft ${TAG}: macOS assets signed, notarized and stapled; publish with: gh release edit ${TAG} --draft=false"
