#!/usr/bin/env bash
#
# BreadSurf 64/128 — Standalone Build, Test & Release Script (Option B Mirror)
#
# Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
# Licensed under the Apache License, Version 2.0.
#
# Usage:
#   ./build.sh [target] [options]
#
# Targets:
#   all / local     Run host C99 unit/security tests + build C64/C128 .prg/.ovl/.cvt/.d81 [default]
#   test            Run host C99 unit & security tests only (zero llvm-mos required)
#   c64             Build C64/C128 binaries, overlays, GEOS .cvt, and breadsurf.d81 + size-check
#   release         Run test + c64 and stage GitHub Release bundle + SHA256SUMS.txt in ./dist/
#   stage-web       Mirror ./dist/ (or browser/build/) into sibling c64ermu/web/site/breadsurf/
#                   and c64ermu/assets/ (Option B: direct short URL for real C64/OTA downloads)
#
# Options:
#   --stage-web     Also mirror built release artifacts into sibling ../c64ermu (or $C64ERMU_ROOT)
#   --out-dir DIR   Override release output directory (default: ./dist)
#   -c, --clean     Clean browser/build and ./dist before building
#   -h, --help      Show this help message
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET="all"
STAGE_WEB=false
DO_CLEAN=false
OUT_DIR="${SCRIPT_DIR}/dist"

usage() {
  sed -n '8,24p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    all|local|test|c64|release|stage-web)
      TARGET="$1"
      shift
      ;;
    --stage-web)
      STAGE_WEB=true
      shift
      ;;
    --out-dir)
      [[ $# -ge 2 ]] || { echo "ERROR: --out-dir requires a path" >&2; exit 2; }
      OUT_DIR="$2"
      shift 2
      ;;
    -c|--clean)
      DO_CLEAN=true
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "ERROR: Unknown argument '$1'" >&2
      usage >&2
      exit 2
      ;;
  esac
done

RELEASE_FILES=(
  "breadsurf.d81"
  "breadsurf.d71"
  "breadsurf-d64.zip"
  "breadsurf.prg"
  "breadsurf80.prg"
  "breadsurf128.prg"
  "dhcp.prg"
  "setup.prg"
  "launcher.prg"
  "protocols.prg"
  "web.ovl"
  "gopher.ovl"
  "irc.ovl"
  "feed.ovl"
  "css.ovl"
  "js.ovl"
  "ntp.ovl"
  "breadsurf.cvt"
)

resolve_c64ermu_root() {
  if [[ -n "${C64ERMU_ROOT:-}" && -d "${C64ERMU_ROOT}/web/site" ]]; then
    (cd "${C64ERMU_ROOT}" && pwd)
    return 0
  fi
  for cand in "${SCRIPT_DIR}/../c64ermu" "${SCRIPT_DIR}/.."; do
    if [[ -d "${cand}/web/site" && -f "${cand}/CMakeLists.txt" ]]; then
      (cd "${cand}" && pwd)
      return 0
    fi
  done
  return 1
}

write_sha256sums() {
  local dir="$1"
  shift
  if command -v shasum >/dev/null 2>&1; then
    (cd "${dir}" && shasum -a 256 "$@" > SHA256SUMS.txt)
  elif command -v sha256sum >/dev/null 2>&1; then
    (cd "${dir}" && sha256sum "$@" > SHA256SUMS.txt)
  fi
}

stage_dist() {
  local src_dir="${SCRIPT_DIR}/browser/build"
  if [[ ! -f "${src_dir}/breadsurf.d81" || ! -f "${src_dir}/breadsurf.prg" ]]; then
    echo "ERROR: Missing built artifacts in ${src_dir}. Run './build.sh c64' first." >&2
    exit 1
  fi
  mkdir -p "${OUT_DIR}"
  local copied=()
  for f in "${RELEASE_FILES[@]}"; do
    if [[ -f "${src_dir}/${f}" ]]; then
      cp "${src_dir}/${f}" "${OUT_DIR}/${f}"
      copied+=("${f}")
    fi
  done
  write_sha256sums "${OUT_DIR}" "${copied[@]}"
  echo "[DIST] Staged ${#copied[@]} BreadSurf release files + SHA256SUMS.txt in ${OUT_DIR}"
}

mirror_to_c64ermu_web() {
  local c64_root=""
  if ! c64_root="$(resolve_c64ermu_root)"; then
    echo "[SKIP] Sibling c64ermu checkout not found (\$C64ERMU_ROOT or ../c64ermu); skipping Option B web mirror."
    return 0
  fi
  local src_dir="${OUT_DIR}"
  if [[ ! -f "${src_dir}/breadsurf.d81" ]]; then
    src_dir="${SCRIPT_DIR}/browser/build"
  fi
  if [[ ! -f "${src_dir}/breadsurf.d81" || ! -f "${src_dir}/breadsurf.prg" ]]; then
    echo "ERROR: No built breadsurf.d81/breadsurf.prg found in ${OUT_DIR} or browser/build" >&2
    exit 1
  fi

  local web_out="${c64_root}/web/site/breadsurf"
  mkdir -p "${web_out}"
  local copied=()
  for f in "${RELEASE_FILES[@]}"; do
    if [[ -f "${src_dir}/${f}" ]]; then
      cp "${src_dir}/${f}" "${web_out}/${f}"
      copied+=("${f}")
    fi
  done
  write_sha256sums "${web_out}" "${copied[@]}"
  echo "[MIRROR] Updated ${web_out} (${#copied[@]} files + SHA256SUMS.txt)"

  # Also refresh bundled assets for -ma breadsurf* presets when present
  for b_root in "${c64_root}/assets/bundled-prod" "${c64_root}/assets/bundled-test" "${c64_root}/assets/bundled"; do
    if [[ -d "${b_root}" ]]; then
      mkdir -p "${b_root}/Disks"
      cp "${web_out}/breadsurf.d81" "${b_root}/Disks/breadsurf.d81"
    fi
  done
  if [[ -d "${c64_root}/assets" ]]; then
    mkdir -p "${c64_root}/assets/breadsurf"
    cp "${web_out}/breadsurf.d81" "${c64_root}/assets/breadsurf/breadsurf.d81"
    if [[ -f "${web_out}/breadsurf.d71" ]]; then
      cp "${web_out}/breadsurf.d71" "${c64_root}/assets/breadsurf/breadsurf.d71"
    fi
    if [[ -f "${web_out}/breadsurf-d64.zip" ]]; then
      cp "${web_out}/breadsurf-d64.zip" "${c64_root}/assets/breadsurf/breadsurf-d64.zip"
    fi
  fi
}

if ${DO_CLEAN}; then
  make -C "${SCRIPT_DIR}/browser" clean
  rm -rf "${OUT_DIR}"
fi

case "${TARGET}" in
  test)
    make -C "${SCRIPT_DIR}/browser" test
    ;;
  c64)
    make -C "${SCRIPT_DIR}/browser" c64
    if ${STAGE_WEB}; then
      stage_dist
      mirror_to_c64ermu_web
    fi
    ;;
  all|local)
    make -C "${SCRIPT_DIR}/browser" test
    make -C "${SCRIPT_DIR}/browser" c64
    if ${STAGE_WEB}; then
      stage_dist
      mirror_to_c64ermu_web
    fi
    ;;
  release)
    make -C "${SCRIPT_DIR}/browser" test
    make -C "${SCRIPT_DIR}/browser" c64
    stage_dist
    if ${STAGE_WEB}; then
      mirror_to_c64ermu_web
    fi
    ;;
  stage-web)
    if [[ ! -f "${OUT_DIR}/breadsurf.d81" && -f "${SCRIPT_DIR}/browser/build/breadsurf.d81" ]]; then
      stage_dist
    fi
    mirror_to_c64ermu_web
    ;;
esac
