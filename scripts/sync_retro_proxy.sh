#!/usr/bin/env bash
#
# Sync or verify parity between c64ermu's canonical RetroNetProxy/CNP/Discovery
# files and the standalone retro-net-proxy repository (../retro-net-proxy or
# $RETRO_NET_PROXY_DIR).
#
# Usage:
#   ./scripts/sync_retro_proxy.sh --check   # Fail non-zero if any shared file drifted
#   ./scripts/sync_retro_proxy.sh --sync    # Copy canonical files from parent c64ermu repo
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BREADSURF_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
if [[ -n "${C64ERMU_ROOT:-}" ]]; then
  C64ERMU_ROOT="${C64ERMU_ROOT}"
elif [[ -f "${BREADSURF_ROOT}/../c64ermu/include/umnet/retro_net_proxy.hpp" ]]; then
  C64ERMU_ROOT="$(cd "${BREADSURF_ROOT}/../c64ermu" && pwd)"
else
  C64ERMU_ROOT="$(cd "${BREADSURF_ROOT}/.." && pwd)"
fi
if [[ -n "${RETRO_NET_PROXY_DIR:-}" ]]; then
  PROXY_ROOT="${RETRO_NET_PROXY_DIR}"
elif [[ -d "${BREADSURF_ROOT}/../retro-net-proxy" ]]; then
  PROXY_ROOT="$(cd "${BREADSURF_ROOT}/../retro-net-proxy" && pwd)"
elif [[ -d "${C64ERMU_ROOT}/../retro-net-proxy" ]]; then
  PROXY_ROOT="$(cd "${C64ERMU_ROOT}/../retro-net-proxy" && pwd)"
elif [[ -d "${C64ERMU_ROOT}/retro-net-proxy" ]]; then
  PROXY_ROOT="$(cd "${C64ERMU_ROOT}/retro-net-proxy" && pwd)"
else
  PROXY_ROOT=""
fi

SHARED_FILES=(
  "include/umnet/retro_net_proxy.hpp"
  "src/umnet/retro_net_proxy.cpp"
  "include/umnet/retro_js_engine.hpp"
  "src/umnet/retro_js_engine.cpp"
  "include/umnet/cnp_server.hpp"
  "src/umnet/cnp_server.cpp"
  "include/umnet/proxy_discovery.hpp"
  "src/umnet/proxy_discovery.cpp"
  "include/umnet/destination_policy.hpp"
  "include/umnet/ip_address.hpp"
  "src/umnet/ip_address.cpp"
  "include/utils_helpers/png_loader.hpp"
  "src/utils_helpers/png_loader.cpp"
)

MODE="${1:---check}"

if [[ "${MODE}" != "--check" && "${MODE}" != "--sync" ]]; then
  echo "Usage: $0 [--check|--sync]" >&2
  exit 2
fi

if [[ ! -f "${C64ERMU_ROOT}/include/umnet/retro_net_proxy.hpp" ]]; then
  if [[ "${MODE}" == "--check" ]]; then
    echo "INFO: Parent c64ermu repository not detected at '${C64ERMU_ROOT}' (standalone BreadSurf checkout); skipping parity check."
    exit 0
  else
    echo "ERROR: Cannot sync; c64ermu source not found at '${C64ERMU_ROOT}'. Set C64ERMU_ROOT=/path/to/c64ermu." >&2
    exit 1
  fi
fi

if [[ -z "${PROXY_ROOT}" || ! -d "${PROXY_ROOT}" ]]; then
  if [[ "${MODE}" == "--check" ]]; then
    echo "INFO: Standalone retro-net-proxy repo not detected alongside c64ermu; skipping parity check."
    exit 0
  else
    echo "ERROR: Standalone retro-net-proxy repo not found. Clone https://github.com/markoer73/retro-net-proxy to ../retro-net-proxy or set RETRO_NET_PROXY_DIR." >&2
    exit 1
  fi
fi

if [[ "${MODE}" == "--sync" ]]; then
  for rel in "${SHARED_FILES[@]}"; do
    src="${C64ERMU_ROOT}/${rel}"
    dst="${PROXY_ROOT}/${rel}"
    mkdir -p "$(dirname "${dst}")"
    cp "${src}" "${dst}"
    echo "SYNCED: ${rel}"
  done
  echo "OK: ${#SHARED_FILES[@]} retro-net-proxy shared files synced from c64ermu."
  exit 0
fi

# --check mode
DRIFT=0
for rel in "${SHARED_FILES[@]}"; do
  src="${C64ERMU_ROOT}/${rel}"
  dst="${PROXY_ROOT}/${rel}"
  if [[ ! -f "${dst}" ]]; then
    echo "DRIFT (missing): ${rel}" >&2
    DRIFT=1
    continue
  fi
  if ! cmp -s "${src}" "${dst}"; then
    echo "DRIFT (differs): ${rel}" >&2
    DRIFT=1
  fi
done

if [[ "${DRIFT}" -ne 0 ]]; then
  echo "ERROR: retro-net-proxy files drifted from c64ermu! Run './scripts/build.sh breadsurf-sync' (or '../retro-net-proxy/build.sh sync')." >&2
  exit 1
fi

echo "OK: All ${#SHARED_FILES[@]} shared retro-net-proxy files match c64ermu byte-for-byte."
