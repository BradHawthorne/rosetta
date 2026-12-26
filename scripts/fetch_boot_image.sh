#!/usr/bin/env bash
set -euo pipefail

source_path="${1:-}"
out_path="${2:-}"

if [[ -z "${source_path}" ]]; then
  echo "Usage: fetch_boot_image.sh <source path or URL> [out path]"
  exit 1
fi

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ -z "${out_path}" ]]; then
  out_path="${repo_root}/templates/boot/boot.2mg"
fi

mkdir -p "$(dirname "${out_path}")"

if [[ "${source_path}" =~ ^https?:// ]]; then
  if command -v curl >/dev/null 2>&1; then
    curl -L -o "${out_path}" "${source_path}"
  elif command -v wget >/dev/null 2>&1; then
    wget -O "${out_path}" "${source_path}"
  else
    echo "Error: curl or wget is required to download a URL."
    exit 1
  fi
else
  if [[ ! -f "${source_path}" ]]; then
    echo "Error: source file not found: ${source_path}"
    exit 1
  fi
  cp "${source_path}" "${out_path}"
fi

if [[ ! -s "${out_path}" ]]; then
  echo "Error: boot image is empty."
  exit 1
fi

echo "Boot image saved to ${out_path}"
